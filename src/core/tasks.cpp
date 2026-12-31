// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/tasks.hpp"

namespace bswm::core {

Tasks::Tasks(int threads) { for (int i = 0; i < threads; ++i) threads_.emplace_back([this] { loop(); }); }

Tasks::~Tasks() {
    { std::lock_guard<std::mutex> l(m_); stop_ = true; queue_.clear(); }
    cv_.notify_all();
    for (auto& t : threads_) t.join();
}

void Tasks::run(Work work) {
    { std::lock_guard<std::mutex> l(m_); queue_.push_back(std::move(work)); }
    cv_.notify_one();
}

void Tasks::drain() {
    std::vector<Done> ready;
    { std::lock_guard<std::mutex> l(m_); ready.swap(done_); }
    for (auto& d : ready) if (d) d();
}

bool Tasks::idle() { std::lock_guard<std::mutex> l(m_); return queue_.empty() && active_ == 0 && done_.empty(); }

void Tasks::loop() {
    std::unique_lock<std::mutex> l(m_);
    while (true) {
        cv_.wait(l, [this] { return stop_ || !queue_.empty(); });
        if (stop_) return;
        Work w = std::move(queue_.front());
        queue_.pop_front();
        ++active_;
        l.unlock();
        Done d = w();
        l.lock();
        --active_;
        done_.push_back(std::move(d));
    }
}

} // namespace bswm::core
