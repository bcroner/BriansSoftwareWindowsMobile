// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "shell/app_switcher.hpp"

#include <algorithm>
#include <csignal>
#include <sys/wait.h>

namespace bswm::shell {

void AppSwitcher::register_app(RunningApp app) {
    auto it = std::find_if(apps_.begin(), apps_.end(), [&](const RunningApp& a) { return a.app_id == app.app_id; });
    if (it == apps_.end()) apps_.push_back(app);
    else if (app.pid > 0) it->pid = app.pid;
    focus_app(app.app_id);
}

void AppSwitcher::focus_app(const std::string& id) {
    auto it = std::find_if(apps_.begin(), apps_.end(), [&](const RunningApp& a) { return a.app_id == id; });
    if (it == apps_.end()) return;
    suspend_all();
    std::rotate(apps_.begin(), it, it + 1);
    apps_.front().state = AppLifecycleState::Foreground;
}

void AppSwitcher::suspend_all() { for (auto& a : apps_) if (a.state == AppLifecycleState::Foreground) a.state = AppLifecycleState::Suspended; }

void AppSwitcher::close_app(const std::string& id) {
    for (size_t i = 0; i < apps_.size(); ++i) {
        if (apps_[i].app_id != id) continue;
        // Each program leads its own session, so its helpers end with it. One that
        // has only just started has no session yet.
        if (apps_[i].pid > 0) { if (::kill(-apps_[i].pid, SIGTERM) != 0) ::kill(apps_[i].pid, SIGTERM); ending_.push_back(apps_[i].pid); }
        apps_.erase(apps_.begin() + (long)i);
        return;
    }
}

void AppSwitcher::reap() {
    auto gone = [](int pid) { return pid > 0 && ::waitpid(pid, nullptr, WNOHANG) != 0; };
    ending_.erase(std::remove_if(ending_.begin(), ending_.end(), gone), ending_.end());
    apps_.erase(std::remove_if(apps_.begin(), apps_.end(), [&](const RunningApp& a) { return gone(a.pid); }), apps_.end());
}

} // namespace bswm::shell
