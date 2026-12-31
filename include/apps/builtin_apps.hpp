// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "apps/app.hpp"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace bswm::apps {

// The sixteen apps that ship with the shell, by the command that opens them.
class BuiltinApps {
public:
    explicit BuiltinApps(AppContext& context);

    bool launch(const std::string& exec_command, const std::string& argument = "");
    void close();
    bool back(); // false when there was nothing to go back to inside the app
    void update(float dt_seconds);
    // Draws the open app in this rectangle of the current window.
    void render(float x, float y, float w, float h, bool desktop_mode);
    // Draws a ringing call or alarm. True while there is one.
    bool render_overlay(float w, float h);

    [[nodiscard]] bool is_app_open() const noexcept { return active_ != nullptr; }
    [[nodiscard]] const std::string& active_exec() const noexcept { return active_exec_; }
    [[nodiscard]] std::string active_title() const { return active_ ? active_->title() : "Start"; }
    [[nodiscard]] bool overlay_wanted() const;
    [[nodiscard]] App* find(const std::string& exec_command) const;
    [[nodiscard]] std::vector<std::string> commands() const;

private:
    std::map<std::string, std::unique_ptr<App>> apps_;
    App* active_{nullptr};
    std::string active_exec_;
};

} // namespace bswm::apps
