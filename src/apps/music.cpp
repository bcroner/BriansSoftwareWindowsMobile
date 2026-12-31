// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/clock.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>

namespace fs = std::filesystem;

namespace bswm::apps {

namespace {

class Music final : public App {
public:
    explicit Music(AppContext& c) : App(c) {}
    const char* title() const override { return "Music"; }
    std::string tile_title() const override { return at_ >= 0 ? "Now playing" : ""; }
    std::string tile_text() const override { return at_ >= 0 ? name(songs_[(size_t)at_]) : ""; }

    void open_with(const std::string& p) override {
        scan();
        auto it = std::find(songs_.begin(), songs_.end(), fs::path(p));
        if (it == songs_.end()) it = songs_.insert(songs_.begin(), p);
        play((int)(it - songs_.begin()));
    }
    void update(float) override { if (at_ >= 0 && ctx.audio.music_finished()) { if (at_ + 1 < (int)songs_.size()) play(at_ + 1); else { ctx.audio.stop_music(); at_ = -1; } } }

    void render() override {
        if (!scanned_) scan();
        if (!ctx.audio.available()) ui::quiet("No sound device found.");
        ui::error_text(error_);
        float bar = at_ >= 0 ? 176.0f : 0;
        if (songs_.empty()) {
            ui::quiet("Put songs in the Music folder. MP3, OGG, FLAC and WAV files play here.");
            if (ImGui::Button("Look again")) scan();
        }
        int pick = -1;
        if (ui::begin_scroll("songs", bar)) {
            ImGuiListClipper clip;
            clip.Begin((int)songs_.size());
            while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                std::string folder = songs_[(size_t)i].parent_path().filename().string();
                if (ui::row(std::to_string(i).c_str(), name(songs_[(size_t)i]), core::sanitize_utf8(folder), i == at_ ? ">" : "AUD", i == at_ ? ui::accent() : IM_COL32(81, 92, 107, 255))) pick = i;
            }
        }
        ui::end_scroll();
        if (pick >= 0) play(pick);
        if (at_ < 0) return;
        ImGui::TextUnformatted(ui::fit(name(songs_[(size_t)at_]), ImGui::GetContentRegionAvail().x).c_str());
        float len = (float)ctx.audio.duration(), pos = sought_ >= 0 ? sought_ : (float)ctx.audio.position();
        ImGui::SetNextItemWidth(-1);
        ImGui::BeginDisabled(len <= 0);
        if (ImGui::SliderFloat("##pos", &pos, 0, std::max(1.0f, len), (core::format_duration(pos) + " / " + core::format_duration(len)).c_str(), ImGuiSliderFlags_NoInput)) sought_ = pos;
        if (ImGui::IsItemDeactivated() && sought_ >= 0) { ctx.audio.seek(sought_); sought_ = -1; }
        ImGui::EndDisabled();
        float w = (ImGui::GetContentRegionAvail().x - 16) / 3;
        if (ImGui::Button("Previous", {w, 48})) play(pos > 3 || at_ == 0 ? at_ : at_ - 1);
        ImGui::SameLine();
        if (at_ >= 0 && ui::primary_button(ctx.audio.music_playing() ? "Pause" : "Play", {w, 48})) ctx.audio.pause_music(ctx.audio.music_playing());
        ImGui::SameLine();
        if (ImGui::Button("Next", {w, 48}) && at_ + 1 < (int)songs_.size()) play(at_ + 1);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##vol", &volume_, 0, 1, "Volume", ImGuiSliderFlags_NoInput)) ctx.audio.set_volume(volume_);
    }

private:
    static std::string name(const fs::path& p) { return core::sanitize_utf8(p.stem().string()); }
    void scan() {
        scanned_ = true;
        fs::path now = at_ >= 0 ? songs_[(size_t)at_] : fs::path();
        songs_.clear();
        std::error_code ec;
        for (fs::recursive_directory_iterator it(core::music_dir(), fs::directory_options::skip_permission_denied, ec), end; !ec && it != end && songs_.size() < 20000; it.increment(ec)) {
            std::string e = core::lower(it->path().extension().string());
            if (e == ".mp3" || e == ".ogg" || e == ".flac" || e == ".wav" || e == ".opus") songs_.push_back(it->path());
        }
        std::sort(songs_.begin(), songs_.end());
        if (now.empty()) return;
        auto at = std::find(songs_.begin(), songs_.end(), now);
        if (at == songs_.end()) at = songs_.insert(songs_.begin(), now);
        at_ = (int)(at - songs_.begin());
    }
    void play(int i) {
        // Pass over files that will not play instead of stopping at one.
        for (; i < (int)songs_.size(); ++i) {
            std::string e;
            if (ctx.audio.play_music(songs_[(size_t)i].string(), e)) { at_ = i; error_.clear(); return; }
            error_ = "Could not play " + name(songs_[(size_t)i]) + ". " + e;
            if (!ctx.audio.available()) break;
        }
        at_ = -1;
    }

    bool scanned_{false};
    int at_{-1};
    float volume_{1}, sought_{-1};
    std::string error_;
    std::vector<fs::path> songs_;
};

} // namespace

std::unique_ptr<App> make_music(AppContext& c) { return std::make_unique<Music>(c); }

} // namespace bswm::apps
