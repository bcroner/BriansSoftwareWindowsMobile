// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/html.hpp"
#include "core/http.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "core/version.hpp"
#include "net/win_mobile_net_bridge.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace bswm::apps {

namespace {

using core::HtmlBlock;

// Search results link through a redirect page that needs scripts; go straight there.
std::string unwrap(const std::string& url) {
    size_t p = url.find("duckduckgo.com/l/?");
    if (p == std::string::npos) return url;
    size_t k = url.find("uddg=", p);
    if (k == std::string::npos) return url;
    std::string v = url.substr(k + 5, url.find('&', k) == std::string::npos ? std::string::npos : url.find('&', k) - k - 5), out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '%' && i + 2 < v.size()) { out += (char)std::strtol(v.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; } else out += v[i];
    }
    return core::starts_with(out, "http") ? out : url;
}

class Browser final : public App {
public:
    explicit Browser(AppContext& c) : App(c) {}
    const char* title() const override { return "BriansWeb"; }
    void open_with(const std::string& a) override { go(core::address_to_url(a, ctx.settings.search_prefix)); }
    bool back() override { if (at_ <= 0) return false; --at_; load(); return true; }

    void render() override {
        if (at_ < 0) go(ctx.settings.home_page);
        if (ImGui::Button("<", {40, 0}) && at_ > 0) { --at_; load(); }
        ImGui::SameLine();
        bool enter = ui::field("##url", "Search or enter an address", &address_, ImGui::GetContentRegionAvail().x - 64, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        ImGui::SameLine();
        if (ImGui::Button("Go", {56, 0}) || enter) if (!core::trim(address_).empty()) go(core::address_to_url(address_, ctx.settings.search_prefix));
        if (loading_) ImGui::ProgressBar(-(float)ImGui::GetTime(), {-1, 4}, "");
        ui::error_text(error_);
        if (!download_.empty()) {
            ui::quiet("This is a file (" + type_ + "), " + std::to_string(std::max<size_t>(1, download_.size() / 1024)) + " KB.");
            if (ui::primary_button("Save to Downloads")) {
                auto path = core::unused_path(core::home_dir() / "Downloads" / file_name());
                if (core::write_file(path, download_)) { ctx.status("Saved " + path.filename().string()); download_.clear(); }
                else error_ = "Could not save the file";
            }
        }
        std::string follow;
        if (ui::begin_scroll("page")) {
            if (top_) { ImGui::SetScrollY(0); top_ = false; }
            float width = ImGui::GetContentRegionAvail().x - 6;
            if (width != width_) { width_ = width; heights_.assign(page_.blocks.size(), -1); }
            for (size_t i = 0; i < page_.blocks.size(); ++i) {
                // Blocks off the screen keep their measured height and are not laid out again.
                if (heights_[i] >= 0 && !ImGui::IsRectVisible({width, std::max(1.0f, heights_[i])})) { ImGui::Dummy({width, heights_[i]}); continue; }
                heights_[i] = block(page_.blocks[i], width, follow);
            }
        }
        ui::end_scroll();
        if (!follow.empty()) go(follow);
    }

private:
    std::string file_name() const {
        std::string u = url_.substr(0, url_.find_first_of("?#")), n = u.substr(u.rfind('/') + 1);
        std::string safe;
        for (char c : n) safe += std::isalnum((unsigned char)c) || std::strchr("._- ", c) ? c : '_';
        while (!safe.empty() && safe[0] == '.') safe.erase(0, 1);
        return safe.empty() ? "download" : safe.substr(0, 120);
    }

    float block(const HtmlBlock& b, float width, std::string& follow) {
        auto* d = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetCursorScreenPos();
        if (b.kind == HtmlBlock::Kind::Rule) { d->AddLine({o.x, o.y + 6}, {o.x + width, o.y + 6}, IM_COL32(80, 86, 96, 255)); ImGui::Dummy({width, 12}); return 12; }
        float base = ImGui::GetFontSize(), size = b.kind == HtmlBlock::Kind::Heading ? base * 1.3f : b.kind == HtmlBlock::Kind::Preformatted ? base * 0.82f : base * 0.95f;
        float line = size * 1.35f, indent = b.kind == HtmlBlock::Kind::Item ? 18.0f : 0, x = indent, y = 0;
        ImFont* f = ImGui::GetFont();
        if (indent > 0) d->AddText(nullptr, size, {o.x + 4, o.y}, IM_COL32(200, 205, 212, 255), "•");
        for (const auto& r : b.runs) {
            bool link = !r.href.empty();
            ImU32 color = link ? IM_COL32(120, 185, 255, 255) : b.kind == HtmlBlock::Kind::Heading ? IM_COL32_WHITE : IM_COL32(222, 226, 232, 255);
            const char *s = r.text.c_str(), *end = s + r.text.size();
            while (s < end) {
                if (*s == '\n') { x = indent; y += line; ++s; continue; }
                const char* e = s;
                while (e < end && *e == ' ') ++e;
                while (e < end && *e != ' ' && *e != '\n') ++e;
                float w = f->CalcTextSizeA(size, FLT_MAX, 0, s, e).x;
                if (x > indent && x + w > width) { x = indent; y += line; while (s < e && *s == ' ') ++s; if (s == e) continue; w = f->CalcTextSizeA(size, FLT_MAX, 0, s, e).x; }
                if (w > width - x && e - s > 1) {
                    // One word wider than the screen: break it.
                    const char* fit_to = s;
                    f->CalcTextSizeA(size, std::max(8.0f, width - x), 0, s, e, &fit_to);
                    if (fit_to <= s) { fit_to = s + 1; while (fit_to < e && ((unsigned char)*fit_to & 0xC0) == 0x80) ++fit_to; }
                    e = fit_to;
                    w = f->CalcTextSizeA(size, FLT_MAX, 0, s, e).x;
                }
                ImVec2 p = {o.x + x, o.y + y};
                d->AddText(nullptr, size, p, color, s, e);
                if (link) {
                    d->AddLine({p.x, p.y + size + 2}, {p.x + w, p.y + size + 2}, IM_COL32(120, 185, 255, 110));
                    if (ui::tapped({p.x, p.y - 5}, {p.x + w, p.y + line + 3})) follow = unwrap(core::resolve_url(url_, r.href));
                }
                x += w;
                s = e;
            }
        }
        float h = y + line + (b.kind == HtmlBlock::Kind::Item ? 2.0f : 8.0f);
        ImGui::Dummy({width, h});
        return h;
    }

    void go(const std::string& url) {
        if (url.empty()) return;
        history_.resize((size_t)(at_ + 1));
        history_.push_back(url);
        if (history_.size() > 100) history_.erase(history_.begin());
        at_ = (int)history_.size() - 1;
        load();
    }
    void show(core::HtmlPage p) { page_ = std::move(p); heights_.assign(page_.blocks.size(), -1); top_ = true; }

    void load() {
        std::string url = history_[(size_t)at_];
        address_ = url_ = url;
        error_.clear();
        download_.clear();
        int ticket = ++ticket_; // replies for a page already left are ignored
        loading_ = false;
        if (core::starts_with(url, "bswm://")) { show(core::parse_html(internal(url))); return; }
        if (!core::starts_with(url, "http://") && !core::starts_with(url, "https://")) {
            show({});
            error_ = "BriansWeb can only open web pages.";
            if (core::starts_with(url, "tel:")) ctx.open("bswm-dialer", url.substr(4));
            if (core::starts_with(url, "mailto:")) ctx.open("bswm-mail", url.substr(7));
            return;
        }
        loading_ = true;
        const auto* stop = &ctx.tasks.stopping();
        ctx.tasks.run([this, url, ticket, stop]() -> core::Tasks::Done {
            core::HttpResponse r = fetch(url, stop);
            core::HtmlPage page;
            bool html = r.type.empty() || r.type.find("html") != std::string::npos, text = core::starts_with(r.type, "text/") || r.type.find("json") != std::string::npos || r.type.find("xml") != std::string::npos;
            if (r.ok && html) page = core::parse_html(r.body); else if (r.ok && text) page = core::parse_plain(r.body.substr(0, 400000));
            return [this, ticket, r = std::move(r), page = std::move(page), shown = html || text] {
                if (ticket != ticket_) return;
                loading_ = false;
                address_ = url_ = r.url;
                type_ = r.type;
                if (!r.ok) { error_ = "Could not open this page. " + r.error; show({}); return; }
                if (r.status >= 400) error_ = "The site answered with error " + std::to_string(r.status) + ".";
                if (!shown) download_ = r.body;
                else if (page.blocks.empty()) error_ += (error_.empty() ? "" : " ") + std::string("This page has no text to show. It may need scripts, which BriansWeb does not run.");
                show(page);
            };
        });
    }

    static core::HttpResponse fetch(std::string url, const std::atomic<bool>* stop) {
        for (int hop = 0; hop < 10 && net::BriansNet::running() && core::starts_with(url, "http://"); ++hop) {
            auto p = net::BriansNet::get(url);
            if (!p.ok) return {false, 0, url, "", "", p.error};
            if (p.status < 300 || p.status >= 400 || p.location.empty()) return {true, p.status, url, p.type, p.body, ""};
            url = core::resolve_url(url, p.location);
        }
        return core::http_get(url, stop);
    }

    std::string internal(const std::string& url) const {
        if (url == "bswm://license") return "<h1>License</h1><p>GNU Affero General Public License, version 3 or later.</p><p>You may use, study, share and change this software. If you offer a changed version over a network, its users must be able to get its source.</p><p><a href='https://www.gnu.org/licenses/agpl-3.0.html'>Full text</a></p>";
        if (url == "bswm://system") {
            const auto& s = ctx.radio.status();
            std::string net = net::BriansNet::running() ? "BriansSoftwareNet at " + net::BriansNet::address() + " for http, libcurl for https" : "libcurl";
            return "<h1>System</h1><ul><li>Shell " BSWM_VERSION "</li><li>Phone: " + std::string(!s.modem_present ? "no radio" : s.simulated ? "simulated" : s.carrier_name) + "</li><li>Wi-Fi: " +
                   (s.wifi_connected ? s.wifi_ssid : s.wifi_enabled ? "on, not connected" : "off or not present") + "</li><li>Web: " + net + "</li></ul>";
        }
        return "<h1>BriansWeb</h1><p>Type a search or an address above.</p>"
               "<ul><li><a href='https://en.m.wikipedia.org/'>Wikipedia</a></li><li><a href='https://lite.cnn.com/'>News (text)</a></li><li><a href='https://github.com/bcroner/BriansSoftwareWindowsMobile'>Project source</a></li>"
               "<li><a href='bswm://license'>License</a></li><li><a href='bswm://system'>System information</a></li></ul>"
               "<p>BriansWeb shows text, headings, lists and links. It does not run scripts, load pictures or fill in forms.</p>";
    }

    std::string address_, url_, error_, type_, download_;
    std::vector<std::string> history_;
    int at_{-1}, ticket_{0};
    bool loading_{false}, top_{false};
    float width_{0};
    core::HtmlPage page_;
    std::vector<float> heights_;
};

} // namespace

std::unique_ptr<App> make_browser(AppContext& c) { return std::make_unique<Browser>(c); }

} // namespace bswm::apps
