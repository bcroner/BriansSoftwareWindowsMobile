// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/app.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <util.h>
#else
#include <pty.h>
#endif

namespace bswm::apps {

namespace {

// A line-based terminal: a real shell on a pseudo-terminal, shown as scrolling
// text. Full-screen programs such as vi are told it is a "dumb" terminal.
class Terminal final : public App {
public:
    explicit Terminal(AppContext& c) : App(c) {}
    ~Terminal() override { stop(); }
    const char* title() const override { return "Terminal"; }

    void update(float) override {
        if (fd_ < 0) return;
        char b[8192];
        // A program that prints without end must not freeze the shell.
        for (int i = 0; i < 16; ++i) {
            ssize_t n = ::read(fd_, b, sizeof b);
            if (n > 0) { feed(b, (size_t)n); continue; }
            if (n == 0 || (errno != EAGAIN && errno != EINTR)) { stop(); lines_.emplace_back("[The shell has ended]"); }
            break;
        }
    }

    void render() override {
        if (fd_ < 0 && !ended_) start();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8, 2});
        if (ui::begin_scroll("out", 104)) {
            bool at_end = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4;
            ImGui::PushFont(nullptr, 15);
            ImGui::PushTextWrapPos(0);
            for (const auto& l : lines_) ImGui::TextUnformatted(l.c_str());
            if (!line_.empty()) ImGui::TextUnformatted(core::sanitize_utf8(line_).c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
            if (at_end) ImGui::SetScrollHereY(1);
        }
        ui::end_scroll();
        ImGui::PopStyleVar();
        if (focus_) { ImGui::SetKeyboardFocusHere(); focus_ = false; }
        if (ui::field("##cmd", "Command", &input_, ImGui::GetContentRegionAvail().x - 80, ImGuiInputTextFlags_EnterReturnsTrue)) run();
        ImGui::SameLine();
        if (ui::primary_button("Run", {72, 0})) run();
        float w = (ImGui::GetContentRegionAvail().x - 24) / 4;
        if (ImGui::Button("Ctrl+C", {w, 38})) send("\x03");
        ImGui::SameLine();
        if (ImGui::Button("Last", {w, 38}) && !last_.empty()) { input_ = last_; focus_ = true; }
        ImGui::SameLine();
        if (ImGui::Button("Clear", {w, 38})) lines_.clear();
        ImGui::SameLine();
        if (ImGui::Button("Restart", {w, 38})) { stop(); ended_ = false; lines_.clear(); }
    }

private:
    void run() {
        if (fd_ < 0) { ended_ = false; start(); }
        send(input_ + "\n");
        if (!input_.empty()) last_ = input_;
        input_.clear();
        focus_ = true;
    }
    void send(const std::string& s) { size_t o = 0; while (fd_ >= 0 && o < s.size()) { ssize_t n = ::write(fd_, s.data() + o, s.size() - o); if (n <= 0) break; o += (size_t)n; } }
    void start() {
        winsize size{40, 60, 0, 0};
        std::string home = core::home_dir().string();
        const char* sh = std::getenv("SHELL");
        std::string shell = sh && *sh ? sh : "/bin/sh";
        pid_ = ::forkpty(&fd_, nullptr, nullptr, &size);
        if (pid_ == 0) {
            if (::chdir(home.c_str()) != 0) {}
            ::setenv("TERM", "dumb", 1);
            ::execl(shell.c_str(), shell.c_str(), (char*)nullptr);
            ::execl("/bin/sh", "sh", (char*)nullptr);
            ::_exit(127);
        }
        if (pid_ < 0) { fd_ = -1; ended_ = true; lines_.emplace_back("Could not start a shell"); return; }
        ::fcntl(fd_, F_SETFL, O_NONBLOCK);
        ::fcntl(fd_, F_SETFD, FD_CLOEXEC);
    }
    void stop() {
        ended_ = true;
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
        if (pid_ > 0) {
            ::kill(pid_, SIGHUP);
            for (int i = 0; i < 20 && ::waitpid(pid_, nullptr, WNOHANG) == 0; ++i) { ::usleep(5000); if (i == 10) ::kill(pid_, SIGKILL); }
        }
        pid_ = -1;
    }
    void feed(const char* p, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            char c = p[i];
            if (esc_ == 1) { esc_ = c == '[' ? 2 : c == ']' ? 3 : 0; continue; }
            if (esc_ == 2) { if (c >= '@' && c <= '~') esc_ = 0; continue; }
            if (esc_ == 3) { if (c == 7) esc_ = 0; else if (c == 27) esc_ = 1; continue; }
            if (c == 27) esc_ = 1;
            else if (c == '\n') { cr_ = false; lines_.push_back(core::sanitize_utf8(line_)); line_.clear(); }
            else if (c == '\r') cr_ = true;
            else if (c == '\b') core::pop_utf8(line_);
            else if (c == '\t') line_.append(8 - line_.size() % 8, ' ');
            else if ((unsigned char)c >= 32) { if (cr_) { line_.clear(); cr_ = false; } if (line_.size() < 4000) line_ += c; }
        }
        if (lines_.size() > 1500) lines_.erase(lines_.begin(), lines_.end() - 1000);
    }

    int fd_{-1};
    pid_t pid_{-1};
    int esc_{0};
    bool cr_{false}, ended_{false}, focus_{false};
    std::string input_, last_, line_;
    std::vector<std::string> lines_;
};

} // namespace

std::unique_ptr<App> make_terminal(AppContext& c) { return std::make_unique<Terminal>(c); }

} // namespace bswm::apps
