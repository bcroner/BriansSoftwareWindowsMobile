// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/process.hpp"
#include "core/text.hpp"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

namespace bswm::core {

namespace {
int spawn(const std::vector<std::string>& argv, int out_fd) {
    if (argv.empty()) return -1;
    std::vector<char*> args;
    for (const auto& a : argv) args.push_back(const_cast<char*>(a.c_str()));
    args.push_back(nullptr);
    pid_t pid = ::fork();
    if (pid != 0) return (int)pid;
    // Between fork and exec only async-signal-safe calls are allowed.
    ::setsid();
    int null = ::open("/dev/null", O_RDWR);
    ::dup2(null, 0);
    if (out_fd >= 0) { ::dup2(out_fd, 1); ::dup2(out_fd, 2); }
    ::execvp(args[0], args.data());
    ::_exit(127);
}
} // namespace

ProcessResult run_process(const std::vector<std::string>& argv, const std::atomic<bool>* cancel) {
    ProcessResult r;
    int p[2];
    if (::pipe(p) != 0) return r;
    ::fcntl(p[0], F_SETFD, FD_CLOEXEC);
    ::fcntl(p[1], F_SETFD, FD_CLOEXEC);
    int pid = spawn(argv, p[1]);
    ::close(p[1]);
    if (pid < 0) { ::close(p[0]); return r; }
    char b[4096];
    while (true) {
        if (cancel && *cancel) { if (::kill(-pid, SIGTERM) != 0) ::kill(pid, SIGTERM); break; }
        pollfd f{p[0], POLLIN, 0};
        if (::poll(&f, 1, 200) <= 0) continue;
        ssize_t n = ::read(p[0], b, sizeof b);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        if (r.output.size() < (4u << 20)) r.output.append(b, (size_t)n);
    }
    ::close(p[0]);
    int st = 0;
    while (::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    r.code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    return r;
}

int start_process(const std::vector<std::string>& argv) { return !argv.empty() && in_path(argv[0]) ? spawn(argv, -1) : -1; }

std::vector<std::string> split_exec(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false, any = false;
    auto put = [&] { if (any) out.push_back(cur); cur.clear(); any = false; };
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') { quoted = !quoted; any = true; }
        else if (c == '\\' && quoted && i + 1 < line.size()) cur += line[++i];
        else if (c == '%' && i + 1 < line.size()) { if (line[++i] == '%') { cur += '%'; any = true; } }
        else if (!quoted && (c == ' ' || c == '\t')) put();
        else { cur += c; any = true; }
    }
    put();
    return out;
}

bool in_path(const std::string& program) {
    if (program.find('/') != std::string::npos) return ::access(program.c_str(), X_OK) == 0;
    const char* path = std::getenv("PATH");
    for (const auto& d : split(path ? path : "/usr/local/bin:/usr/bin:/bin", ':'))
        if (::access(((d.empty() ? "." : d) + "/" + program).c_str(), X_OK) == 0) return true;
    return false;
}

} // namespace bswm::core
