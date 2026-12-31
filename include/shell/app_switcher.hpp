// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bswm::shell {

enum class AppLifecycleState : uint8_t { Foreground, Suspended, Tombstoned };

struct RunningApp {
    std::string app_id; // its command
    std::string display_name;
    int pid{-1};        // -1 for an app inside the shell
    AppLifecycleState state{AppLifecycleState::Foreground};
};

// Open apps, most recent first.
class AppSwitcher {
public:
    void register_app(RunningApp app);
    void focus_app(const std::string& app_id);
    void suspend_all();
    // Ends the program when the app has one of its own.
    void close_app(const std::string& app_id);
    // Drops programs that have ended.
    void reap();
    [[nodiscard]] const std::vector<RunningApp>& apps() const noexcept { return apps_; }

private:
    std::vector<RunningApp> apps_;
    std::vector<int> ending_;
};

} // namespace bswm::shell
