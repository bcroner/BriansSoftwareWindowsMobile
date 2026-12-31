// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/texture.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

namespace fs = std::filesystem;

namespace bswm::apps {

namespace {

std::string extension(const fs::path& p) { return core::lower(p.extension().string()); }

std::string size_text(std::uintmax_t n) {
    char b[32];
    if (n < 1024) std::snprintf(b, sizeof b, "%d bytes", (int)n);
    else if (n < (1u << 20)) std::snprintf(b, sizeof b, "%.0f KB", (double)n / 1024);
    else if (n < (1u << 30)) std::snprintf(b, sizeof b, "%.1f MB", (double)n / (1 << 20));
    else std::snprintf(b, sizeof b, "%.1f GB", (double)n / (1 << 30));
    return b;
}

class Files final : public App {
public:
    explicit Files(AppContext& c) : App(c), dir_(core::home_dir()) {}
    const char* title() const override { return "File Explorer"; }
    void open_with(const std::string& a) override { std::error_code ec; image_.reset(); if (fs::is_directory(a, ec)) enter(a); else { enter(fs::path(a).parent_path()); open(a); } }
    void hidden() override { image_.reset(); picked_.clear(); loaded_ = false; }
    bool back() override {
        if (image_) { image_.reset(); return true; }
        if (!picked_.empty()) { picked_.clear(); return true; }
        if (dir_ == core::home_dir() || dir_ == dir_.root_path()) return false;
        enter(dir_.parent_path());
        return true;
    }

    void render() override {
        if (image_) { picture(); return; }
        if (!loaded_) scan();
        ui::quiet(shown_path());
        float w = (ImGui::GetContentRegionAvail().x - 24) / 4;
        if (ImGui::Button("Up", {w, 40}) && dir_.has_parent_path()) enter(dir_.parent_path());
        ImGui::SameLine();
        if (ImGui::Button("Home", {w, 40})) enter(core::home_dir());
        ImGui::SameLine();
        if (ImGui::Button("Folder", {w, 40})) {
            std::error_code ec;
            auto p = core::unused_path(dir_ / "New folder");
            if (fs::create_directory(p, ec)) { scan(); pick(p); } else error_ = "Could not create a folder here";
        }
        ImGui::SameLine();
        if (ImGui::Button(hidden_files_ ? "Fewer" : "All", {w, 40})) { hidden_files_ = !hidden_files_; scan(); }
        ui::error_text(error_);
        if (!picked_.empty()) actions();
        fs::path go;
        if (ui::begin_scroll("list")) {
            if (items_.empty()) ui::quiet("This folder is empty.");
            ImGuiListClipper clip;
            clip.Begin((int)items_.size());
            while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const auto& it = items_[(size_t)i];
                ImGui::PushID(i);
                if (ui::row("r", it.name, it.folder ? "Folder" : size_text(it.size), it.folder ? "DIR" : glyph(it.path), it.folder ? IM_COL32(180, 130, 20, 255) : IM_COL32(81, 92, 107, 255), 52)) go = it.path;
                ImGui::SameLine(0, 4);
                if (ImGui::Button("...", {48, 56})) pick(it.path);
                ImGui::PopID();
            }
        }
        ui::end_scroll();
        if (!go.empty()) open(go);
    }

private:
    struct Item { fs::path path; std::string name; bool folder; std::uintmax_t size; };

    std::string shown_path() const {
        std::string d = dir_.string(), h = core::home_dir().string();
        return core::sanitize_utf8(core::starts_with(d + "/", h + "/") ? "Home" + d.substr(h.size()) : d);
    }
    static const char* glyph(const fs::path& p) {
        std::string e = extension(p);
        if (images().count(e)) return "PIC";
        if (sounds().count(e)) return "AUD";
        if (e == ".csv") return "XLS";
        return "FILE";
    }
    static const std::set<std::string>& images() { static const std::set<std::string> s = {".jpg", ".jpeg", ".png", ".bmp", ".gif", ".webp", ".tif", ".tiff"}; return s; }
    static const std::set<std::string>& sounds() { static const std::set<std::string> s = {".mp3", ".ogg", ".flac", ".wav", ".opus"}; return s; }

    void enter(const fs::path& p) { dir_ = p; picked_.clear(); error_.clear(); scan(); }
    void pick(const fs::path& p) { picked_ = p; rename_ = p.filename().string(); sure_ = false; }
    void scan() {
        loaded_ = true;
        items_.clear();
        std::error_code ec;
        for (fs::directory_iterator it(dir_, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
            std::string n = it->path().filename().string();
            if (!hidden_files_ && n[0] == '.') continue;
            std::error_code e2;
            bool folder = it->is_directory(e2);
            auto size = folder ? 0 : it->file_size(e2);
            items_.push_back({it->path(), core::sanitize_utf8(n), folder, e2 ? 0 : size});
        }
        if (ec) error_ = "Could not open this folder: " + ec.message();
        std::sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) { return a.folder != b.folder ? a.folder : core::lower(a.name) < core::lower(b.name); });
    }
    void open(const fs::path& p) {
        std::error_code ec;
        if (fs::is_directory(p, ec)) { enter(p); return; }
        std::string e = extension(p);
        error_.clear();
        if (images().count(e)) { image_ = ui::load_texture(ctx.renderer, p.string(), error_); if (!image_) error_ = "Could not open this picture"; else image_name_ = core::sanitize_utf8(p.filename().string()); }
        else if (sounds().count(e)) ctx.open("bswm-music", p.string());
        else if (e == ".csv") ctx.open("bswm-sheets", p.string());
        else if (core::ends_with(core::lower(p.string()), ".slides.md")) ctx.open("bswm-slides", p.string());
        else ctx.open("bswm-word", p.string());
    }
    void actions() {
        ui::field("##rename", "Name", &rename_);
        float w = (ImGui::GetContentRegionAvail().x - 16) / 3;
        if (ui::primary_button("Rename", {w, 40})) {
            std::error_code ec;
            fs::path to = dir_ / rename_;
            if (rename_.empty() || rename_.find('/') != std::string::npos || rename_ == "." || rename_ == "..") error_ = "That name can't be used";
            else if (to == picked_) picked_.clear();
            else if (fs::exists(fs::symlink_status(to, ec))) error_ = "Something here already has that name";
            else { fs::rename(picked_, to, ec); if (ec) error_ = ec.message(); else { picked_.clear(); error_.clear(); scan(); } }
        }
        ImGui::SameLine();
        if (sure_ ? ui::primary_button("Really delete", {w, 40}, IM_COL32(190, 40, 50, 255)) : ImGui::Button("Delete", {w, 40})) { if (sure_) trash(); else sure_ = true; }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {w, 40})) { picked_.clear(); error_.clear(); }
    }
    // Deleted files go to the desktop trash folder, where they can be recovered.
    void trash() {
        std::error_code ec;
        fs::path t = core::data_dir().parent_path() / "Trash" / "files";
        fs::create_directories(t, ec);
        fs::rename(picked_, core::unused_path(t / picked_.filename()), ec);
        if (ec) error_ = "Could not move this to the trash: " + ec.message(); else { ctx.status("Moved to the trash"); picked_.clear(); error_.clear(); scan(); }
    }
    void picture() {
        ui::quiet(image_name_);
        ImVec2 a = ImGui::GetContentRegionAvail();
        a.y -= 52;
        float s = std::min({a.x / (float)image_->w, a.y / (float)image_->h, 4.0f});
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (a.x - (float)image_->w * s) / 2);
        ImGui::Image(image_->id(), {(float)image_->w * s, (float)image_->h * s});
        ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 56);
        if (ImGui::Button("Back to folder", {-1, 44})) image_.reset();
    }

    fs::path dir_, picked_;
    bool loaded_{false}, hidden_files_{false}, sure_{false};
    std::vector<Item> items_;
    std::string error_, rename_, image_name_;
    std::shared_ptr<ui::Texture> image_;
};

} // namespace

std::unique_ptr<App> make_files(AppContext& c) { return std::make_unique<Files>(c); }

} // namespace bswm::apps
