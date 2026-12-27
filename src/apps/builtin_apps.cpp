// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/builtin_apps.hpp"
#include "imgui.h"
#include <cstdio>
#include <cstring>

namespace bswm::apps {

BuiltinApps::BuiltinApps() {
    call_log_ = {
        "Brian Croner — Outgoing (Just now)",
        "Brians Software R&D — Incoming (11:20 AM)"
    };
    messages_ = {
        {"Brian Croner", "Welcome to BriansSoftwareWindowsMobile v0.4!", false},
        {"Brian Croner", "Clean-room AGPL-3.0-or-later shell running.", true}
    };
    std::snprintf(url_buf_, sizeof(url_buf_), "bswm://start/clean-room-manifesto");
    current_page_title_ = "BriansWeb — Clean-Room Mobile Architecture";
    current_page_body_ =
        "BriansSoftwareWindowsMobile is built 100% from scratch under GNU AGPL-3.0-or-later.\n\n"
        "• Zero proprietary binaries or leaked headers\n"
        "• Native C++20 / SDL2 / Dear ImGui compositor\n"
        "• Seamless Mobile <-> Continuum desktop docking";
}

void BuiltinApps::launch(const std::string& exec_command) {
    if (exec_command == "bswm-dialer") {
        active_app_ = ActiveAppId::Dialer;
    } else if (exec_command == "bswm-sms") {
        active_app_ = ActiveAppId::Messaging;
    } else if (exec_command == "bswm-browser") {
        active_app_ = ActiveAppId::Browser;
    }
}

void BuiltinApps::update(float dt_seconds) {
    if (in_call_) {
        call_duration_sec_ += dt_seconds;
    }
}

std::string BuiltinApps::active_title() const {
    switch (active_app_) {
        case ActiveAppId::Dialer: return "BriansDialer (Phone)";
        case ActiveAppId::Messaging: return "BriansSMS (Messaging)";
        case ActiveAppId::Browser: return "BriansWeb (Browser)";
        default: return "Start";
    }
}

std::string BuiltinApps::latest_sms_preview() const {
    if (messages_.empty()) {
        return "No unread messages";
    }
    return messages_.back().text;
}

void BuiltinApps::render(float x, float y, float w, float h, bool desktop_mode) {
    if (active_app_ == ActiveAppId::None) {
        return;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(14, 16, 20, 255));

    if (!desktop_mode) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + 38.0f), IM_COL32(0, 120, 215, 255));
        dl->AddText(ImVec2(x + 14.0f, y + 9.0f), IM_COL32(255, 255, 255, 255), active_title().c_str());
        ImGui::SetCursorScreenPos(ImVec2(x + w - 74.0f, y + 6.0f));
        if (ImGui::Button("Close", ImVec2(62.0f, 26.0f))) {
            close();
            return;
        }
        y += 38.0f;
        h -= 38.0f;
    }

    switch (active_app_) {
        case ActiveAppId::Dialer: render_dialer(x, y, w, h); break;
        case ActiveAppId::Messaging: render_messaging(x, y, w, h); break;
        case ActiveAppId::Browser: render_browser(x, y, w, h); break;
        default: break;
    }
}

void BuiltinApps::render_dialer(float x, float y, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(x + 16.0f, y + 14.0f), ImVec2(x + w - 16.0f, y + 66.0f), IM_COL32(28, 32, 38, 255));
    dl->AddText(nullptr, 26.0f, ImVec2(x + 26.0f, y + 26.0f), IM_COL32(255, 255, 255, 255), dialed_number_.c_str());

    ImGui::SetCursorScreenPos(ImVec2(x + w - 86.0f, y + 22.0f));
    if (ImGui::Button("Del", ImVec2(58.0f, 34.0f)) && !dialed_number_.empty()) {
        dialed_number_.pop_back();
    }

    if (in_call_) {
        int secs = (int)call_duration_sec_;
        char status_buf[64]{};
        std::snprintf(status_buf, sizeof(status_buf), "ACTIVE 5G VOICE CALL  %02d:%02d", secs / 60, secs % 60);
        dl->AddRectFilled(ImVec2(x + 16.0f, y + 76.0f), ImVec2(x + w - 16.0f, y + 112.0f), IM_COL32(16, 124, 16, 255));
        dl->AddText(ImVec2(x + 26.0f, y + 84.0f), IM_COL32(255, 255, 255, 255), status_buf);
    }

    const char* keys[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"};
    const float pad_top = in_call_ ? y + 124.0f : y + 84.0f;
    const float gap = 10.0f;
    const float kw = (w - 32.0f - gap * 2.0f) / 3.0f;
    const float kh = 54.0f;

    for (int i = 0; i < 12; ++i) {
        int col = i % 3;
        int row = i / 3;
        float bx = x + 16.0f + col * (kw + gap);
        float by = pad_top + row * (kh + gap);
        ImGui::SetCursorScreenPos(ImVec2(bx, by));
        ImGui::PushID(3000 + i);
        if (ImGui::Button(keys[i], ImVec2(kw, kh)) && dialed_number_.size() < 18) {
            dialed_number_ += keys[i];
        }
        ImGui::PopID();
    }

    float call_btn_y = pad_top + 4.0f * (kh + gap) + 6.0f;
    ImGui::SetCursorScreenPos(ImVec2(x + 16.0f, call_btn_y));
    ImGui::PushStyleColor(ImGuiCol_Button, in_call_ ? IM_COL32(200, 35, 45, 255) : IM_COL32(16, 124, 16, 255));
    if (ImGui::Button(in_call_ ? "End Call" : "Call", ImVec2(w - 32.0f, 46.0f))) {
        if (!in_call_ && !dialed_number_.empty()) {
            in_call_ = true;
            call_duration_sec_ = 0.0f;
            call_log_.insert(call_log_.begin(), dialed_number_ + " — Dialed (Active)");
        } else {
            in_call_ = false;
        }
    }
    ImGui::PopStyleColor();

    float log_y = call_btn_y + 60.0f;
    if (log_y + 30.0f < y + h) {
        dl->AddText(nullptr, 14.0f, ImVec2(x + 16.0f, log_y), IM_COL32(150, 160, 175, 255), "RECENT CALLS");
        log_y += 24.0f;
        for (const auto& entry : call_log_) {
            if (log_y + 24.0f > y + h - 8.0f) break;
            dl->AddText(nullptr, 15.0f, ImVec2(x + 16.0f, log_y), IM_COL32(230, 235, 240, 240), entry.c_str());
            log_y += 24.0f;
        }
    }
}

void BuiltinApps::render_messaging(float x, float y, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float my = y + 16.0f;
    for (const auto& m : messages_) {
        if (my + 66.0f > y + h - 64.0f) break;
        float bx = m.outgoing ? (x + 56.0f) : (x + 16.0f);
        float bw = w - 72.0f;
        ImU32 bubble_col = m.outgoing ? IM_COL32(0, 120, 215, 255) : IM_COL32(38, 42, 48, 255);
        dl->AddRectFilled(ImVec2(bx, my), ImVec2(bx + bw, my + 54.0f), bubble_col);
        dl->AddText(nullptr, 13.0f, ImVec2(bx + 10.0f, my + 6.0f), IM_COL32(210, 230, 255, 220), m.sender.c_str());
        dl->AddText(nullptr, 15.0f, ImVec2(bx + 10.0f, my + 24.0f), IM_COL32(255, 255, 255, 255), m.text.c_str());
        my += 64.0f;
    }

    float input_y = y + h - 52.0f;
    ImGui::SetCursorScreenPos(ImVec2(x + 16.0f, input_y));
    ImGui::SetNextItemWidth(w - 112.0f);
    bool enter = ImGui::InputText("##smsinput", sms_draft_, sizeof(sms_draft_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SetCursorScreenPos(ImVec2(x + w - 88.0f, input_y));
    if ((ImGui::Button("Send", ImVec2(72.0f, 32.0f)) || enter) && sms_draft_[0] != '\0') {
        messages_.push_back({"You", std::string(sms_draft_), true});
        sms_draft_[0] = '\0';
    }
}

void BuiltinApps::render_browser(float x, float y, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(ImVec2(x + 16.0f, y + 12.0f));
    ImGui::SetNextItemWidth(w - 96.0f);
    bool go = ImGui::InputText("##urlbar", url_buf_, sizeof(url_buf_), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SetCursorScreenPos(ImVec2(x + w - 72.0f, y + 12.0f));
    if (ImGui::Button("Go", ImVec2(56.0f, 30.0f)) || go) {
        current_page_title_ = std::string("Loaded: ") + url_buf_;
        current_page_body_ =
            "Clean-room HTTP/TLS sandbox ready.\n\n"
            "Requested URI: " + std::string(url_buf_) + "\n"
            "Engine: BriansWeb Lightweight Renderer (AGPL-3.0-or-later)";
    }

    // Quick Bookmarks Bar
    float bm_y = y + 50.0f;
    ImGui::SetCursorScreenPos(ImVec2(x + 16.0f, bm_y));
    if (ImGui::Button("Manifesto", ImVec2(96.0f, 26.0f))) {
        std::snprintf(url_buf_, sizeof(url_buf_), "bswm://start/clean-room-manifesto");
        current_page_title_ = "BriansWeb — Clean-Room Mobile Architecture";
        current_page_body_ = "All components authored from scratch under GNU AGPL-3.0-or-later.";
    }
    ImGui::SetCursorScreenPos(ImVec2(x + 120.0f, bm_y));
    if (ImGui::Button("AGPLv3", ImVec2(84.0f, 26.0f))) {
        std::snprintf(url_buf_, sizeof(url_buf_), "bswm://license/agpl-3.0");
        current_page_title_ = "GNU Affero General Public License v3.0";
        current_page_body_ = "Source freedom guaranteed for local and network-hosted deployments.";
    }
    ImGui::SetCursorScreenPos(ImVec2(x + 212.0f, bm_y));
    if (ImGui::Button("System Info", ImVec2(104.0f, 26.0f))) {
        std::snprintf(url_buf_, sizeof(url_buf_), "bswm://about/kernel-hal");
        current_page_title_ = "System & Telephony HAL Diagnostics";
        current_page_body_ = "Radio: 5G NR Ready | Compositor: SDL2 / Wayland | Shell: v0.4.0";
    }

    float page_y = y + 88.0f;
    dl->AddRectFilled(ImVec2(x + 16.0f, page_y), ImVec2(x + w - 16.0f, y + h - 16.0f), IM_COL32(24, 27, 34, 255));
    dl->AddText(nullptr, 20.0f, ImVec2(x + 28.0f, page_y + 16.0f), IM_COL32(100, 185, 255, 255), current_page_title_.c_str());
    dl->AddText(nullptr, 15.0f, ImVec2(x + 28.0f, page_y + 52.0f), IM_COL32(230, 235, 240, 245), current_page_body_.c_str(), nullptr, w - 56.0f);
}

} // namespace bswm::apps
