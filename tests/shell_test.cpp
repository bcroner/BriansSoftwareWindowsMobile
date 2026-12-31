// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "check.hpp"
#include "core/storage.hpp"
#include "hal/device.hpp"
#include "hal/radio_service.hpp"
#include "shell/action_center.hpp"
#include "shell/all_apps_drawer.hpp"
#include "shell/app_switcher.hpp"
#include "shell/live_tile_grid.hpp"
#include "shell/lock_screen.hpp"
#include "core/process.hpp"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <functional>
#include <thread>
#include <unistd.h>

using namespace bswm;
namespace fs = std::filesystem;

static bool wait_for(hal::RadioService& r, const std::function<bool()>& ok) {
    for (int i = 0; i < 800; ++i) { r.drain(); if (ok()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    return false;
}

static shell::LiveTile tile(const char* id, shell::TileSize s) { shell::LiveTile t; t.id = id; t.title = id; t.size = s; return t; }

static void test_grid(const fs::path& dir) {
    using shell::TileSize;
    shell::LiveTileGrid g;
    g.add_tile(tile("a", TileSize::Medium));
    g.add_tile(tile("b", TileSize::Small));
    g.add_tile(tile("c", TileSize::Wide));
    g.add_tile(tile("d}\"{", TileSize::Small));
    auto l = g.compute_layout(0, 0, 430, 10); // unit = 100
    CHECK_EQ(l[0].w, 210.0f);
    CHECK_EQ(l[1].x, 220.0f);
    CHECK_EQ(l[2].y, 220.0f);
    CHECK_EQ(l[2].w, 430.0f);
    CHECK_EQ(l[3].x, 330.0f); // fills the gap beside b
    CHECK_EQ(l[3].y, 0.0f);
    for (size_t i = 0; i < l.size(); ++i) for (size_t k = i + 1; k < l.size(); ++k)
        CHECK(l[i].x + l[i].w <= l[k].x || l[k].x + l[k].w <= l[i].x || l[i].y + l[i].h <= l[k].y || l[k].y + l[k].h <= l[i].y);
    std::string path = (dir / "layout.json").string();
    g.move_tile(0, 3);
    CHECK(g.save_layout(path));
    shell::LiveTileGrid h;
    CHECK(h.load_layout(path));
    CHECK_EQ(h.tiles().size(), (size_t)4);
    CHECK_EQ(h.tiles()[2].id, "d}\"{"); // braces used to break the old reader
    CHECK_EQ(h.tiles()[3].id, "a");
    // The version 0.6 file still loads.
    core::write_file(dir / "old.json", "{\n  \"version\": 1,\n  \"tiles\": [\n    {\"id\":\"phone\",\"title\":\"Phone\",\"front_glyph\":\"CALL\",\"live_badge_title\":\"x\",\"live_badge_text\":\"y\",\"exec_command\":\"bswm-dialer\",\"size\":4,\"r\":16,\"g\":124,\"b\":16}\n  ]\n}\n");
    CHECK(h.load_layout((dir / "old.json").string()));
    CHECK(h.tiles()[0].size == TileSize::Wide && h.tiles()[0].g == 124);
    core::write_file(dir / "junk.json", "{\"tiles\":[");
    CHECK(!h.load_layout((dir / "junk.json").string()));
    CHECK_EQ(h.tiles().size(), (size_t)1);
    h.set_scroll_limit(100);
    h.on_touch_scroll(500);
    CHECK_EQ(h.scroll_offset(), 100.0f);
    h.set_scroll_limit(-20);
    CHECK_EQ(h.scroll_offset(), 0.0f);
}

static void test_screens(const fs::path& dir) {
    shell::LockScreen k;
    auto swipe = [&] { k.begin_swipe_up(800); k.update_swipe_up(300, 800); k.end_swipe_up(); };
    k.require_pin(true);
    swipe();
    CHECK(k.is_locked() && k.is_asking_pin());
    swipe();
    CHECK(k.is_locked());
    k.unlock();
    CHECK(!k.is_locked());
    k.lock();
    CHECK(!k.is_asking_pin());
    k.require_pin(false);
    k.begin_swipe_up(800); k.update_swipe_up(780, 800); k.end_swipe_up();
    CHECK(k.is_locked()); // too short
    swipe();
    CHECK(!k.is_locked());

    shell::ActionCenter c;
    c.set_toggle("wifi", true, false);
    CHECK(!c.is_enabled("wifi"));
    c.flip("quiet");
    CHECK(c.is_enabled("quiet"));
    for (int i = 0; i < 60; ++i) c.notify("A", std::to_string(i), "", "");
    CHECK_EQ(c.notifications().size(), (size_t)50);
    CHECK_EQ(c.notifications()[0].title, "59");
    CHECK(c.take_new() && !c.take_new());
    c.dismiss(0);
    c.dismiss(999);
    CHECK_EQ(c.notifications()[0].title, "58");

    shell::AllAppsDrawer d;
    size_t built_in = d.apps().size();
    CHECK_EQ(built_in, (size_t)16);
    core::write_file(dir / "u" / "good.desktop", "[Desktop Entry]\nType=Application\nName=Zed\nExec=sh %U\n[Desktop Action x]\nName=Wrong\nExec=wrong\n");
    core::write_file(dir / "u" / "hidden.desktop", "[Desktop Entry]\nType=Application\nName=No\nExec=sh\nNoDisplay=true\n");
    core::write_file(dir / "u" / "gone.desktop", "[Desktop Entry]\nType=Application\nName=Gone\nExec=no-such-program-x\n");
    core::write_file(dir / "s" / "good.desktop", "[Desktop Entry]\nType=Application\nName=Shadowed\nExec=sh\n");
    core::write_file(dir / "s" / "num.desktop", "[Desktop Entry]\nType=Application\nName=2048\nExec=sh\n");
    d.scan_installed({dir / "u", dir / "s", dir / "missing"});
    CHECK_EQ(d.apps().size(), built_in + 2);
    CHECK_EQ(d.apps().front().name, "2048");
    CHECK_EQ(d.apps().back().name, "Zed");
    CHECK(d.has_letter('#') && d.has_letter('Z') && !d.has_letter('X'));
    d.jump_to_letter('X');
    CHECK_EQ((int)d.take_jump(), 0);
    d.jump_to_letter('Z');
    CHECK(d.take_jump() == 'Z' && d.take_jump() == 0);

    shell::AppSwitcher w;
    w.register_app({"one", "One"});
    int pid = core::start_process({"sleep", "60"});
    w.register_app({"two", "Two", pid});
    w.focus_app("one");
    CHECK_EQ(w.apps()[0].app_id, "one");
    CHECK(w.apps()[1].state == shell::AppLifecycleState::Suspended);
    w.reap();
    CHECK_EQ(w.apps().size(), (size_t)2);
    w.close_app("two");
    CHECK_EQ(w.apps().size(), (size_t)1);
    bool gone = false;
    for (int i = 0; i < 200 && !gone; ++i) { w.reap(); gone = ::kill(pid, 0) != 0; ::usleep(10000); }
    CHECK(gone);
}

static void test_device(const fs::path& dir) {
    auto put = [&](const char* p, const char* v) { fs::create_directories((dir / p).parent_path()); core::write_file(dir / p, v); };
    CHECK(!hal::Device(dir / "none").battery());
    put("class/power_supply/hidpp/type", "Battery\n");
    put("class/power_supply/hidpp/scope", "Device\n");
    put("class/power_supply/hidpp/capacity", "5\n");
    put("class/power_supply/ac/type", "Mains\n");
    CHECK(!hal::Device(dir).battery());
    put("class/power_supply/bms/type", "Battery\n");
    put("class/power_supply/bms/capacity", "73\n");
    put("class/power_supply/bms/status", "Charging\n");
    put("class/leds/white:flash/max_brightness", "255\n");
    put("class/leds/white:flash/brightness", "0\n");
    put("class/backlight/panel/max_brightness", "1000\n");
    put("class/backlight/panel/brightness", "500\n");
    put("class/backlight/panel/bl_power", "0\n");
    hal::Device d(dir);
    auto b = d.battery();
    CHECK(b && b->percent == 73 && b->charging);
    CHECK(d.has_flashlight() && d.set_flashlight(true));
    CHECK_EQ(core::read_file(dir / "class/leds/white:flash/brightness").value_or(""), "255");
    CHECK(d.set_brightness(0));
    CHECK_EQ(core::read_file(dir / "class/backlight/panel/brightness").value_or(""), "50");
    CHECK(d.set_screen(false));
    CHECK_EQ(core::read_file(dir / "class/backlight/panel/bl_power").value_or(""), "4");
}

static void test_simulated_radio() {
    auto sim = std::make_shared<hal::SimulatedTelephonyHAL>();
    hal::RadioService r(sim);
    CHECK(wait_for(r, [&] { return r.status().simulated; }));
    hal::Result got{true, "unset"};
    r.dial("not a number", [&](const hal::Result& x) { got = x; });
    CHECK(wait_for(r, [&] { return got.error != "unset"; }));
    CHECK(!got.ok);
    r.dial("555-0100");
    CHECK(wait_for(r, [&] { return !r.calls().empty() && r.calls()[0].state == hal::CallState::Active; }));
    CHECK_EQ(r.calls()[0].number, "5550100");
    r.hang_up(r.calls()[0].id);
    CHECK(wait_for(r, [&] { return r.calls().empty(); }));
    r.send_sms("5550100", "hello");
    std::vector<hal::ReceivedSms> in;
    CHECK(wait_for(r, [&] { for (auto& s : r.take_received()) in.push_back(s); return !in.empty(); }));
    CHECK_EQ(in[0].text, "[Simulated reply] hello");
    r.forget_sms(in[0].id);
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    r.drain();
    CHECK(r.take_received().empty()); // delivered once only
    r.set_cellular(false);
    CHECK(wait_for(r, [&] { return !r.status().wwan_enabled; }));
}

int main() {
    std::string dir = (fs::temp_directory_path() / "bswm-shell-XXXXXX").string();
    if (!mkdtemp(dir.data())) return 1;
    setenv("HOME", dir.c_str(), 1);
    for (const char* v : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"}) unsetenv(v);
    test_grid(dir);
    test_screens(dir);
    test_device(fs::path(dir) / "sys");
    test_simulated_radio();
    fs::remove_all(dir);
    return REPORT("shell");
}
