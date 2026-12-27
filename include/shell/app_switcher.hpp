// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bswm::shell {
enum class AppLifecycleState : uint8_t { Foreground, Suspended, Tombstoned };
struct RunningApp { std::string app_id; std::string display_name; int pid{-1}; AppLifecycleState state{AppLifecycleState::Foreground}; };
class AppSwitcher {
public:
    void register_app(RunningApp app);
    void focus_app(const std::string& app_id);
    void close_app(const std::string& app_id);
    [[nodiscard]] const std::vector<RunningApp>& apps() const noexcept { return apps_; }
private:
    std::vector<RunningApp> apps_;
};
} // namespace bswm::shell
