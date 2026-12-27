// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <string>
#include <vector>

namespace bswm::apps {

enum class ActiveAppId {
    None,
    Dialer,
    Messaging,
    Browser
};

struct SmsMessage {
    std::string sender;
    std::string text;
    bool outgoing{false};
};

class BuiltinApps {
public:
    BuiltinApps();

    void launch(const std::string& exec_command);
    void close() noexcept { active_app_ = ActiveAppId::None; in_call_ = false; }
    void update(float dt_seconds);

    // Renders the active app inside the given viewport rectangle
    void render(float x, float y, float w, float h, bool desktop_mode);

    [[nodiscard]] bool is_app_open() const noexcept { return active_app_ != ActiveAppId::None; }
    [[nodiscard]] ActiveAppId active_app() const noexcept { return active_app_; }
    [[nodiscard]] std::string active_title() const;
    [[nodiscard]] std::string latest_sms_preview() const;

private:
    void render_dialer(float x, float y, float w, float h);
    void render_messaging(float x, float y, float w, float h);
    void render_browser(float x, float y, float w, float h);

    ActiveAppId active_app_{ActiveAppId::None};

    // Dialer state
    std::string dialed_number_{"714-555-0199"};
    bool in_call_{false};
    float call_duration_sec_{0.0f};
    std::vector<std::string> call_log_;

    // Messaging state
    char sms_draft_[256]{};
    std::vector<SmsMessage> messages_;

    // Browser state
    char url_buf_[256]{};
    std::string current_page_title_;
    std::string current_page_body_;
};

} // namespace bswm::apps
