// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/storage.hpp"
#include "core/version.hpp"
#include "net/win_mobile_net_bridge.hpp"
#include "shell/shell_app.hpp"

#include "imgui.h"
#include "imgui_impl_sdlrenderer2.h"
#include <SDL.h>
#include <SDL_image.h>
#include <curl/curl.h>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <unistd.h>

namespace {

void usage(const char* name) {
    std::printf(
        "BriansSoftwareWindowsMobile " BSWM_VERSION "\n\n"
        "Usage: %s [options]\n"
        "  --kiosk             fill the screen, as on a phone\n"
        "  --scale N           enlarge the interface N times\n"
        "  --simulate-radio    pretend phone radio, for trying calls and texts (F9 rings)\n"
        "  --net-tap NAME      send http through BriansSoftwareNet on this TAP device (Linux)\n"
        "  --headless          open every app without a display, then exit\n"
        "  --screenshots DIR   with --headless, save a picture of each screen\n"
        "  --version, --help\n", name);
}

void load_font(ImGuiIO& io) {
    const char* candidates[] = {
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/SFNS.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    };
    // Later fonts fill in characters the first one lacks.
    const char* extras[] = {
        "/usr/share/fonts/truetype/noto/NotoSansMath-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSansSymbols2-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
    };
    auto exists = [](const char* p) { std::error_code ec; return std::filesystem::exists(p, ec); };
    ImGui::GetStyle().FontSizeBase = 19;
    bool found = false;
    for (const char* p : candidates) if (!found && exists(p)) found = io.Fonts->AddFontFromFileTTF(p, 19) != nullptr;
    if (!found) io.Fonts->AddFontDefault();
    ImFontConfig merge;
    merge.MergeMode = true;
    for (const char* p : extras) if (exists(p)) io.Fonts->AddFontFromFileTTF(p, 19, &merge);
}

void draw_frame(SDL_Window* window, SDL_Renderer* renderer, bswm::shell::ShellApp& shell, float dt) {
    int w = 1, h = 1, pw = 1, ph = 1;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GetRendererOutputSize(renderer, &pw, &ph);
    ImGuiIO& io = ImGui::GetIO();
    shell.fit_window(w, h);
    const float s = shell.scale();
    io.DisplaySize = {std::max(1.0f, (float)w / s), std::max(1.0f, (float)h / s)};
    io.DisplayFramebufferScale = {(float)pw / io.DisplaySize.x, (float)ph / io.DisplaySize.y};
    io.DeltaTime = std::max(0.0001f, dt);
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui::NewFrame();
    shell.frame(dt, io.DisplaySize.x, io.DisplaySize.y);
    ImGui::Render();
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    // The backend leaves enlarging to us, on a phone and on a Retina display alike.
    SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderSetScale(renderer, 1, 1);
}

bool save_picture(SDL_Renderer* r, const std::filesystem::path& path) {
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(r, &w, &h);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    bool ok = s && SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0 && IMG_SavePNG(s, path.c_str()) == 0;
    SDL_FreeSurface(s);
    return ok;
}

// Opens every screen and draws it for a while. Returns the process exit code.
int smoke_test(SDL_Window* window, SDL_Renderer* renderer, bswm::shell::ShellApp& shell, const std::string& folder) {
    int frames = 0, failures = 0;
    if (!folder.empty()) std::filesystem::create_directories(folder);
    auto screen = [&](const std::string& name) {
        size_t corners = 0;
        // Draw into a picture rather than the window: without a display, not
        // every SDL release gives a resized window a surface of the new size.
        int w = 1, h = 1;
        SDL_GetWindowSize(window, &w, &h);
        SDL_Texture* canvas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
        if (!canvas || SDL_SetRenderTarget(renderer, canvas) != 0) { std::fprintf(stderr, "No canvas for %s: %s\n", name.c_str(), SDL_GetError()); ++failures; }
        for (int i = 0; i < 40; ++i, ++frames) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) shell.event(e);
            draw_frame(window, renderer, shell, 1 / 60.0f);
            corners = (size_t)ImGui::GetDrawData()->TotalVtxCount;
            SDL_Delay(1);
        }
        if (corners < 50) { std::fprintf(stderr, "Screen %s drew nothing\n", name.c_str()); ++failures; }
        if (!folder.empty() && !save_picture(renderer, std::filesystem::path(folder) / (name + ".png"))) { std::fprintf(stderr, "Could not save %s: %s\n", name.c_str(), SDL_GetError()); ++failures; }
        SDL_SetRenderTarget(renderer, nullptr);
        SDL_DestroyTexture(canvas);
    };
    screen("lock");
    shell.unlock_for_test();
    screen("start");
    shell.drawer().open();
    screen("all-apps");
    shell.drawer().toggle_letter_overlay();
    screen("letters");
    shell.drawer().close();
    shell.action_center().notify("Shell", "Smoke test", "A notification", "");
    shell.action_center().open();
    screen("action-center");
    shell.action_center().close();
    auto commands = shell.builtin().commands();
    for (const auto& c : commands) {
        shell.open(c);
        if (shell.builtin().active_exec() != c) { std::fprintf(stderr, "%s did not open\n", c.c_str()); ++failures; }
        screen(c);
    }
    // Every built-in entry in All apps must lead somewhere.
    for (const auto& a : shell.drawer().apps()) if (a.exec_command.rfind("bswm-", 0) == 0 && !shell.builtin().find(a.exec_command)) { std::fprintf(stderr, "Nothing opens for %s\n", a.name.c_str()); ++failures; }
    shell.show_switcher(true);
    screen("recent-apps");
    shell.show_switcher(false);
    if (auto* sim = shell.simulated_radio()) {
        sim->ring("+15550123");
        SDL_Delay(1200);
        screen("incoming-call");
        for (const auto& call : sim->calls()) sim->hang_up(call.id);
        SDL_Delay(1200);
        screen("after-call");
    }
    shell.open("bswm-sheets");
    shell.action_center().set_toggle("continuum", true);
    SDL_SetWindowSize(window, 1220, 740);
    screen("continuum");
    std::printf("Smoke test: %d apps, %d frames, %d failures\n", (int)commands.size(), frames, failures);
    return failures ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    bswm::shell::ShellOptions opt;
    std::string tap;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a value\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--headless") opt.headless = true;
        else if (a == "--kiosk") opt.kiosk = true;
        else if (a == "--simulate-radio") opt.simulate = true;
        else if (a == "--screenshots") opt.screenshots = value();
        else if (a == "--net-tap") tap = value();
        else if (a == "--scale") { opt.scale = (float)std::atof(value().c_str()); if (!(opt.scale >= 0.5f && opt.scale <= 8)) { std::fprintf(stderr, "--scale takes a number from 0.5 to 8\n"); return 2; } }
        else if (a == "--version") { std::printf("%s\n", BSWM_VERSION); return 0; }
        else if (a == "--help" || a == "-h") { usage(argv[0]); return 0; }
        else { std::fprintf(stderr, "Unknown option %s\n", a.c_str()); usage(argv[0]); return 2; }
    }
    if (opt.headless) {
        // The test opens and changes things, so it gets an empty home of its own.
        std::string home = (std::filesystem::temp_directory_path() / "bswm-XXXXXX").string();
        if (!mkdtemp(home.data())) { std::perror("mkdtemp"); return 1; }
        setenv("HOME", home.c_str(), 1);
        for (const char* v : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"}) unsetenv(v);
    }
    std::signal(SIGPIPE, SIG_IGN);
    curl_global_init(CURL_GLOBAL_DEFAULT);
    if (!tap.empty()) {
        std::string error;
        if (!bswm::net::BriansNet::open_tap(tap, error)) { std::fprintf(stderr, "Could not use %s: %s\n", tap.c_str(), error.c_str()); return 1; }
    }

    if (opt.headless) { SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy"); SDL_SetHint(SDL_HINT_AUDIODRIVER, "dummy"); }
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError()); return 1; }
    Uint32 flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (opt.kiosk && !opt.headless ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    SDL_Window* window = SDL_CreateWindow("BriansSoftwareWindowsMobile", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 450, 820, flags);
    if (!window) { std::fprintf(stderr, "Could not open a window: %s\n", SDL_GetError()); SDL_Quit(); return 1; }
    SDL_Renderer* renderer = opt.headless ? nullptr : SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE); // virtual machines have no GPU
    if (!renderer) { std::fprintf(stderr, "Could not draw: %s\n", SDL_GetError()); SDL_DestroyWindow(window); SDL_Quit(); return 1; }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigInputTextCursorBlink = !opt.headless;
#if defined(__APPLE__)
    io.ConfigMacOSXBehaviors = true;
#endif
    auto& platform = ImGui::GetPlatformIO();
    platform.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* t) { SDL_SetClipboardText(t); };
    platform.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* {
        static std::string held;
        char* t = SDL_GetClipboardText();
        held = t ? t : "";
        SDL_free(t);
        return held.c_str();
    };
    load_font(io);
    ImGui_ImplSDLRenderer2_Init(renderer);
    SDL_StartTextInput();

    int code = 0;
    {
        bswm::shell::ShellApp shell(window, renderer, opt);
        if (opt.headless) code = smoke_test(window, renderer, shell, opt.screenshots);
        Uint64 last = SDL_GetPerformanceCounter();
        while (!opt.headless && shell.running()) {
            SDL_Event e;
            // Rest between frames when nothing moves; any input ends the wait at once.
            bool smooth = shell.wants_smooth_frames();
            if (!smooth && SDL_WaitEventTimeout(&e, 100)) shell.event(e);
            while (SDL_PollEvent(&e)) shell.event(e);
            Uint64 now = SDL_GetPerformanceCounter();
            float dt = std::min(0.25f, (float)((double)(now - last) / (double)SDL_GetPerformanceFrequency()));
            last = now;
            draw_frame(window, renderer, shell, dt);
            SDL_RenderPresent(renderer);
            // Vsync paces the loop where there is one; software drawing has none.
            Uint64 spent = (SDL_GetPerformanceCounter() - now) * 1000 / SDL_GetPerformanceFrequency();
            if (smooth && spent < 4) SDL_Delay((Uint32)(16 - spent));
        }
    }
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    IMG_Quit();
    SDL_Quit();
    curl_global_cleanup();
    if (opt.headless) { std::error_code ec; std::filesystem::remove_all(bswm::core::home_dir(), ec); }
    return code;
}
