// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/http.hpp"
#include "core/json.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/texture.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <map>

namespace fs = std::filesystem;

namespace bswm::apps {

namespace {

constexpr int kTile = 256, kMaxZoom = 19;

// OpenStreetMap, following its tile policy: a real User-Agent, a week-long
// cache, two downloads at a time, credit on the map, and no bulk fetching.
class Maps final : public App {
public:
    explicit Maps(AppContext& c) : App(c) {
        const char* s = std::getenv("BSWM_TILE_SERVER");
        server_ = s && *s ? s : "https://tile.openstreetmap.org";
        if (auto j = core::load_json(file())) { zoom_ = j->integer("zoom", 1, kMaxZoom, 4); x_ = std::clamp(j->num("x", x_), 0.0, 1.0); y_ = std::clamp(j->num("y", y_), 0.0, 1.0); }
    }
    const char* title() const override { return "Maps"; }
    void hidden() override {
        core::save_json(file(), core::Json::object().set("zoom", zoom_).set("x", x_).set("y", y_));
        tiles_.clear();
    }

    void render() override {
        bool enter = ui::field("##find", "Find a place", &query_, ImGui::GetContentRegionAvail().x - 80, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        ImGui::BeginDisabled(searching_);
        if ((ui::primary_button("Find", {72, 0}) || enter) && !searching_ && !core::trim(query_).empty()) search();
        ImGui::EndDisabled();
        ui::error_text(error_);
        for (size_t i = 0; i < found_.size(); ++i) if (ui::row(std::to_string(i).c_str(), found_[i].name)) { x_ = found_[i].x; y_ = found_[i].y; zoom_ = 15; pin_ = true; pin_x_ = x_; pin_y_ = y_; found_.clear(); break; }
        map();
    }

private:
    struct Tile { std::shared_ptr<ui::Texture> tex; bool asked{false}; double failed{-1}; int used{0}; };
    struct Place { std::string name; double x, y; };
    static fs::path file() { return core::data_dir() / "maps.json"; }

    void map() {
        ImVec2 p = ImGui::GetCursorScreenPos(), a = ImGui::GetContentRegionAvail();
        if (a.x < 40 || a.y < 40) return;
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##map", a);
        double world = kTile * std::pow(2.0, zoom_);
        auto& io = ImGui::GetIO();
        if (ImGui::IsItemActive()) { x_ -= io.MouseDelta.x / world; y_ -= io.MouseDelta.y / world; }
        if (ImGui::IsItemHovered() && io.MouseWheel != 0) zoom(io.MouseWheel > 0 ? 1 : -1);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) zoom(1);
        x_ -= std::floor(x_);
        y_ = std::clamp(y_, 0.0, 1.0);
        world = kTile * std::pow(2.0, zoom_);
        auto* d = ImGui::GetWindowDrawList();
        ImVec2 q = {p.x + a.x, p.y + a.y};
        d->PushClipRect(p, q, true);
        d->AddRectFilled(p, q, IM_COL32(42, 46, 54, 255));
        double left = x_ * world - a.x / 2, top = y_ * world - a.y / 2;
        int n = 1 << zoom_;
        ++frame_;
        for (int ty = (int)std::floor(top / kTile); ty * kTile < top + a.y; ++ty) for (int tx = (int)std::floor(left / kTile); tx * kTile < left + a.x; ++tx) {
            if (ty < 0 || ty >= n) continue;
            Tile& t = tile(zoom_, ((tx % n) + n) % n, ty);
            ImVec2 o = {p.x + (float)(tx * (double)kTile - left), p.y + (float)(ty * (double)kTile - top)};
            if (t.tex) d->AddImage(t.tex->id(), o, {o.x + kTile, o.y + kTile});
        }
        if (pin_) {
            double dx = pin_x_ - x_;
            dx -= std::round(dx);
            ImVec2 c = {p.x + a.x / 2 + (float)(dx * world), p.y + a.y / 2 + (float)((pin_y_ - y_) * world)};
            d->AddTriangleFilled({c.x, c.y}, {c.x - 9, c.y - 20}, {c.x + 9, c.y - 20}, IM_COL32(209, 52, 56, 255));
            d->AddCircleFilled({c.x, c.y - 22}, 11, IM_COL32(209, 52, 56, 255));
            d->AddCircleFilled({c.x, c.y - 22}, 4, IM_COL32_WHITE);
        }
        const char* credit = "© OpenStreetMap contributors";
        ImVec2 cs = ImGui::GetFont()->CalcTextSizeA(13, FLT_MAX, 0, credit);
        d->AddRectFilled({q.x - cs.x - 10, q.y - 20}, q, IM_COL32(255, 255, 255, 215));
        d->AddText(nullptr, 13, {q.x - cs.x - 5, q.y - 18}, IM_COL32(20, 20, 20, 255), credit);
        d->PopClipRect();
        ImGui::SetCursorScreenPos({q.x - 58, p.y + 10});
        if (ui::primary_button("+", {48, 48})) zoom(1);
        ImGui::SetCursorScreenPos({q.x - 58, p.y + 64});
        if (ui::primary_button("-", {48, 48})) zoom(-1);
        if (tiles_.size() > 240) for (auto it = tiles_.begin(); it != tiles_.end();) it = it->second.used < frame_ - 2 && (it->second.tex || it->second.failed > 0) ? tiles_.erase(it) : std::next(it);
    }
    void zoom(int by) { zoom_ = std::clamp(zoom_ + by, 1, kMaxZoom); }

    Tile& tile(int z, int tx, int ty) {
        std::string key = std::to_string(z) + "/" + std::to_string(tx) + "/" + std::to_string(ty);
        Tile& t = tiles_[key];
        t.used = frame_;
        if (t.tex || t.asked || loading_ >= 2 || (t.failed > 0 && ImGui::GetTime() - t.failed < 20)) return t;
        t.asked = true;
        ++loading_;
        const auto* stop = &ctx.tasks.stopping();
        ctx.tasks.run([this, key, url = server_ + "/" + key + ".png", stop]() -> core::Tasks::Done {
            fs::path cached = core::cache_dir() / "tiles" / (key + ".png");
            std::error_code ec;
            auto age = fs::file_time_type::clock::now() - fs::last_write_time(cached, ec);
            bool fresh = !ec && age < std::chrono::hours(24 * 7);
            auto old = core::read_file(cached);
            std::string bytes = old.value_or("");
            if (!old || !fresh) {
                auto r = core::http_get(url, stop, 2u << 20);
                if (r.ok && r.status == 200) { bytes = r.body; core::write_file(cached, bytes); }
            }
            return [this, key, bytes] {
                --loading_;
                auto it = tiles_.find(key);
                if (it == tiles_.end()) return; // the map was closed
                it->second.asked = false;
                it->second.tex = ui::texture_from_bytes(ctx.renderer, bytes);
                it->second.failed = it->second.tex ? -1 : std::max(0.001, ImGui::GetTime());
                if (!it->second.tex) error_ = "Could not load the map. Check your connection."; else if (core::starts_with(error_, "Could not load")) error_.clear();
            };
        });
        return t;
    }
    void search() {
        searching_ = true;
        error_.clear();
        found_.clear();
        std::string url = "https://nominatim.openstreetmap.org/search?format=jsonv2&limit=5&q=" + core::url_encode(core::trim(query_));
        const auto* stop = &ctx.tasks.stopping();
        ctx.tasks.run([this, url, stop]() -> core::Tasks::Done {
            auto r = core::http_get(url, stop, 1u << 20);
            std::vector<Place> places;
            if (auto j = core::Json::parse(r.body); r.ok && r.status == 200 && j) for (const auto& e : j->items()) {
                double lat = std::clamp(std::atof(e.str("lat").c_str()), -85.0, 85.0) * M_PI / 180, lon = std::atof(e.str("lon").c_str());
                places.push_back({core::sanitize_utf8(e.str("display_name")), (lon + 180) / 360, (1 - std::log(std::tan(lat) + 1 / std::cos(lat)) / M_PI) / 2});
            }
            return [this, places, ok = r.ok && r.status == 200] {
                searching_ = false;
                found_ = places;
                error_ = !ok ? "Could not search. Check your connection." : places.empty() ? "Nothing found." : "";
            };
        });
    }

    std::string server_, query_, error_;
    int zoom_{4}, frame_{0}, loading_{0};
    double x_{0.23}, y_{0.38}, pin_x_{0}, pin_y_{0};
    bool pin_{false}, searching_{false};
    std::map<std::string, Tile> tiles_;
    std::vector<Place> found_;
};

} // namespace

std::unique_ptr<App> make_maps(AppContext& c) { return std::make_unique<Maps>(c); }

} // namespace bswm::apps
