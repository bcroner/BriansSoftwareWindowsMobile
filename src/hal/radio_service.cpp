// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "hal/radio_service.hpp"

#include <chrono>

namespace bswm::hal {

RadioService::RadioService(std::shared_ptr<SimulatedTelephonyHAL> sim) : sim_(std::move(sim)) {
    watcher_ = std::thread([this] { watch(); });
    worker_ = std::thread([this] { work(); });
}

RadioService::~RadioService() {
    { std::lock_guard<std::mutex> l(m_); stop_ = true; }
    cv_.notify_all();
    watch_cv_.notify_all();
    watcher_.join();
    worker_.join();
}

TelephonyHAL& RadioService::hal(std::unique_ptr<TelephonyHAL>& own) {
    if (sim_) return *sim_;
    if (!own) own = make_system_hal();
    return *own;
}

void RadioService::watch() {
    std::unique_ptr<TelephonyHAL> own;
    TelephonyHAL& h = hal(own);
    for (int tick = 0;; ++tick) {
        auto calls = h.calls();
        std::vector<ReceivedSms> texts;
        SignalStatus st;
        bool full = tick % 2 == 0;
        if (full) { st = h.query_signal(); texts = h.received_sms(); }
        std::unique_lock<std::mutex> l(m_);
        // An ended call is reported once, so keep it until the UI has seen it.
        std::vector<CallInfo> ended;
        for (auto& c : new_calls_) if (c.state == CallState::Ended) ended.push_back(c);
        new_calls_ = calls;
        for (auto& c : ended) {
            bool again = false;
            for (auto& n : new_calls_) again = again || n.id == c.id;
            if (!again) new_calls_.push_back(c);
        }
        if (full) {
            new_status_ = st;
            std::set<std::string> present;
            for (auto& t : texts) { present.insert(t.id); if (seen_sms_.insert(t.id).second) new_sms_.push_back(t); }
            for (auto it = seen_sms_.begin(); it != seen_sms_.end();) it = present.count(*it) ? std::next(it) : seen_sms_.erase(it);
        }
        watch_cv_.wait_for(l, std::chrono::milliseconds(calls.empty() ? 1000 : 400), [this] { return stop_ || nudge_; });
        if (nudge_) { nudge_ = false; tick = -1; }
        if (stop_) return;
    }
}

void RadioService::work() {
    std::unique_ptr<TelephonyHAL> own;
    TelephonyHAL& h = hal(own);
    std::unique_lock<std::mutex> l(m_);
    while (true) {
        cv_.wait(l, [this] { return stop_ || !queue_.empty(); });
        if (stop_) return;
        auto job = std::move(queue_.front());
        queue_.pop_front();
        l.unlock();
        Result r = job.first(h);
        l.lock();
        replies_.emplace_back(std::move(job.second), r);
        nudge_ = true;
        watch_cv_.notify_all();
    }
}

void RadioService::drain() {
    std::vector<std::pair<Reply, Result>> replies;
    {
        std::lock_guard<std::mutex> l(m_);
        replies.swap(replies_);
        status_ = new_status_;
        calls_ = new_calls_;
        for (size_t i = new_calls_.size(); i-- > 0;) if (new_calls_[i].state == CallState::Ended) new_calls_.erase(new_calls_.begin() + (long)i);
        for (auto& t : new_sms_) sms_.push_back(std::move(t));
        new_sms_.clear();
    }
    for (auto& r : replies) if (r.first) r.first(r.second);
}

std::vector<ReceivedSms> RadioService::take_received() { std::vector<ReceivedSms> out; out.swap(sms_); return out; }

void RadioService::post(Command c, Reply r) {
    { std::lock_guard<std::mutex> l(m_); queue_.emplace_back(std::move(c), std::move(r)); }
    cv_.notify_one();
}

void RadioService::forget_sms(const std::string& id) { post([id](TelephonyHAL& h) { return h.delete_sms(id); }, {}); }
void RadioService::dial(const std::string& n, Reply r) { post([n](TelephonyHAL& h) { return h.dial(n); }, std::move(r)); }
void RadioService::accept(const std::string& id, Reply r) { post([id](TelephonyHAL& h) { return h.accept(id); }, std::move(r)); }
void RadioService::hang_up(const std::string& id, Reply r) { post([id](TelephonyHAL& h) { return h.hang_up(id); }, std::move(r)); }
void RadioService::dtmf(const std::string& id, char d) { post([id, d](TelephonyHAL& h) { return h.send_dtmf(id, d); }, {}); }
void RadioService::send_sms(const std::string& to, const std::string& body, Reply r) { post([to, body](TelephonyHAL& h) { return h.send_sms(to, body); }, std::move(r)); }
void RadioService::set_wifi(bool on, Reply r) { post([on](TelephonyHAL& h) { return h.set_wifi_enabled(on); }, std::move(r)); }
void RadioService::set_cellular(bool on, Reply r) { post([on](TelephonyHAL& h) { return h.set_wwan_enabled(on); }, std::move(r)); }
void RadioService::set_bluetooth(bool on, Reply r) { post([on](TelephonyHAL& h) { return h.set_bluetooth_enabled(on); }, std::move(r)); }

} // namespace bswm::hal
