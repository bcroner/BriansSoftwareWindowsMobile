// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "hal/telephony_hal.hpp"

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace bswm::hal {

// Owns the radio on two background threads: one watches it, one carries out
// requests, so a slow text never hides an incoming call.
class RadioService {
public:
    using Reply = std::function<void(const Result&)>;

    // `simulated` null means the real radio.
    explicit RadioService(std::shared_ptr<SimulatedTelephonyHAL> simulated = nullptr);
    ~RadioService();
    RadioService(const RadioService&) = delete;
    RadioService& operator=(const RadioService&) = delete;

    // UI thread: delivers replies and refreshes status(), calls() and new texts.
    void drain();
    [[nodiscard]] const SignalStatus& status() const noexcept { return status_; }
    [[nodiscard]] const std::vector<CallInfo>& calls() const noexcept { return calls_; }
    // Texts that arrived. Call forget_sms() once each is safely stored.
    std::vector<ReceivedSms> take_received();
    void forget_sms(const std::string& id);

    void dial(const std::string& number, Reply reply = {});
    void accept(const std::string& id, Reply reply = {});
    void hang_up(const std::string& id, Reply reply = {});
    void dtmf(const std::string& id, char digit);
    void send_sms(const std::string& to, const std::string& body, Reply reply = {});
    void set_wifi(bool on, Reply reply = {});
    void set_cellular(bool on, Reply reply = {});
    void set_bluetooth(bool on, Reply reply = {});

private:
    using Command = std::function<Result(TelephonyHAL&)>;
    void post(Command c, Reply r);
    void watch();
    void work();
    TelephonyHAL& hal(std::unique_ptr<TelephonyHAL>& own);

    std::shared_ptr<SimulatedTelephonyHAL> sim_;
    std::mutex m_;
    std::condition_variable cv_, watch_cv_;
    bool stop_{false}, nudge_{false};
    std::deque<std::pair<Command, Reply>> queue_;
    std::vector<std::pair<Reply, Result>> replies_;
    SignalStatus new_status_, status_;
    std::vector<CallInfo> new_calls_, calls_;
    std::vector<ReceivedSms> new_sms_, sms_;
    std::set<std::string> seen_sms_;
    std::thread watcher_, worker_;
};

} // namespace bswm::hal
