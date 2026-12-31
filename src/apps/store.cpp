// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/process.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <set>
#include <unistd.h>

namespace bswm::apps {

namespace {

struct Package { std::string id, name, about; };

// Offers Debian packages. On the phone image a small root helper does the
// installing; elsewhere the app shows the command to type.
class Store final : public App {
public:
    explicit Store(AppContext& c) : App(c) {}
    const char* title() const override { return "App Store"; }
    std::string tile_title() const override { return "Open-source apps"; }

    void render() override {
        if (!loaded_) load();
        ui::error_text(error_);
        if (!apt_) ui::quiet("The store installs Debian packages, and this system does not use them.");
        else if (!busy_.empty()) ui::quiet("Installing " + busy_ + ". This can take a few minutes.");
        else if (!can_install()) ui::quiet("Tap an app to see the command that installs it.");
        else ui::quiet("Free apps from Debian. Installed apps appear in All apps.");
        const Package* pick = nullptr;
        if (ui::begin_scroll("store")) for (const auto& p : packages_) {
            bool have = installed_.count(p.id) > 0;
            if (ui::row(p.id.c_str(), p.name, p.about, have ? "OK" : "GET", have ? IM_COL32(16, 124, 16, 255) : 0) && !have && apt_ && busy_.empty()) pick = &p;
        }
        ui::end_scroll();
        if (pick) install(*pick);
    }

private:
    static bool can_install() { return ::access("/usr/local/sbin/bswm-install", X_OK) == 0; }
    void load() {
        loaded_ = true;
        apt_ = core::in_path("dpkg-query");
        std::string text;
        for (const char* p : {"/usr/share/bswm/store.list", BSWM_SOURCE_DIR "/data/store.list"}) if (text.empty()) text = core::read_file(p).value_or("");
        for (const auto& l : core::split(text, '\n')) {
            auto f = core::split(l, '|');
            if (f.size() == 3 && l[0] != '#') packages_.push_back({f[0], f[1], f[2]});
        }
        if (packages_.empty()) error_ = "The app list is missing.";
        refresh();
    }
    void refresh() {
        if (!apt_) return;
        const auto* stop = &ctx.tasks.stopping();
        ctx.tasks.run([this, stop]() -> core::Tasks::Done {
            auto r = core::run_process({"dpkg-query", "-W", "-f", "${db:Status-Status} ${Package}\n"}, stop);
            std::set<std::string> have;
            for (const auto& l : core::split(r.output, '\n')) if (core::starts_with(l, "installed ")) have.insert(l.substr(10));
            return [this, have] { installed_ = have; };
        });
    }
    void install(const Package& p) {
        if (!can_install()) { error_ = "To install " + p.name + ", run: sudo apt install " + p.id; return; }
        busy_ = p.name;
        error_.clear();
        const auto* stop = &ctx.tasks.stopping();
        ctx.tasks.run([this, p, stop]() -> core::Tasks::Done {
            auto r = core::run_process({"systemctl", "start", "bswm-install@" + p.id + ".service"}, stop);
            return [this, p, r] {
                busy_.clear();
                if (r.code == 0) ctx.notifications.notify("App Store", p.name + " is installed", "Find it in All apps", "");
                else error_ = "Could not install " + p.name + ". " + core::trim(core::sanitize_utf8(r.output));
                refresh();
            };
        });
    }

    bool loaded_{false}, apt_{false};
    std::string error_, busy_;
    std::vector<Package> packages_;
    std::set<std::string> installed_;
};

} // namespace

std::unique_ptr<App> make_store(AppContext& c) { return std::make_unique<Store>(c); }

} // namespace bswm::apps
