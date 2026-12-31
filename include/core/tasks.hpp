// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace bswm::core {

// Runs slow work off the UI thread. `work` returns the function that applies
// its result, and drain() calls that one on the UI thread.
class Tasks {
public:
    using Done = std::function<void()>;
    using Work = std::function<Done()>;

    explicit Tasks(int threads = 3);
    ~Tasks();
    Tasks(const Tasks&) = delete;
    Tasks& operator=(const Tasks&) = delete;

    void run(Work work);
    void drain();
    [[nodiscard]] const std::atomic<bool>& stopping() const noexcept { return stop_; }
    [[nodiscard]] bool idle();

private:
    void loop();
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Work> queue_;
    std::vector<Done> done_;
    int active_{0};
    std::atomic<bool> stop_{false};
    std::vector<std::thread> threads_;
};

} // namespace bswm::core
