// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/builtin_apps.hpp"
#include "ui/widgets.hpp"

namespace bswm::apps {

BuiltinApps::BuiltinApps(AppContext& c) {
    apps_["bswm-dialer"] = make_dialer(c);
    apps_["bswm-sms"] = make_messaging(c);
    apps_["bswm-browser"] = make_browser(c);
    apps_["bswm-mail"] = make_mail(c);
    apps_["bswm-clock"] = make_clock(c);
    apps_["bswm-calc"] = make_calculator(c);
    apps_["bswm-camera"] = make_camera(c);
    apps_["bswm-files"] = make_files(c);
    apps_["bswm-music"] = make_music(c);
    apps_["bswm-maps"] = make_maps(c);
    apps_["bswm-settings"] = make_settings(c);
    apps_["bswm-store"] = make_store(c);
    apps_["bswm-term"] = make_terminal(c);
    apps_["bswm-word"] = make_word(c);
    apps_["bswm-sheets"] = make_sheets(c);
    apps_["bswm-slides"] = make_slides(c);
}

App* BuiltinApps::find(const std::string& e) const { auto it = apps_.find(e); return it == apps_.end() ? nullptr : it->second.get(); }

std::vector<std::string> BuiltinApps::commands() const { std::vector<std::string> v; for (auto& a : apps_) v.push_back(a.first); return v; }

bool BuiltinApps::launch(const std::string& exec, const std::string& argument) {
    App* a = find(exec);
    if (!a) return false;
    if (active_ && active_ != a) active_->hidden();
    active_ = a;
    active_exec_ = exec;
    if (!argument.empty()) a->open_with(argument);
    return true;
}

void BuiltinApps::close() {
    if (active_) active_->hidden();
    active_ = nullptr;
    active_exec_.clear();
}

bool BuiltinApps::back() { return active_ && active_->back(); }
void BuiltinApps::update(float dt) { for (auto& a : apps_) a.second->update(dt); }

bool BuiltinApps::overlay_wanted() const { for (auto& a : apps_) if (a.second->wants_overlay()) return true; return false; }

void BuiltinApps::render(float x, float y, float w, float h, bool desktop) {
    if (!active_) return;
    App* app = active_; // the app may open another one while it draws
    ImGui::SetCursorScreenPos({x, y});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(14, 16, 20, 255));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16, 12});
    ImGui::PushID(active_exec_.c_str());
    if (ImGui::BeginChild("##app", {w, h}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (!desktop) ui::heading(app->title());
        app->render();
    }
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

bool BuiltinApps::render_overlay(float w, float h) {
    for (auto& a : apps_) {
        if (!a.second->wants_overlay()) continue;
        ImGui::SetCursorScreenPos({0, 0});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(8, 12, 20, 255));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {24, 60});
        if (ImGui::BeginChild("##overlay", {w, h}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar)) a.second->render_overlay();
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        return true;
    }
    return false;
}

} // namespace bswm::apps
