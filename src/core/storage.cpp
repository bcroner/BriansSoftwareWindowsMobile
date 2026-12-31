// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/storage.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace bswm::core {

namespace {
fs::path xdg(const char* var, const char* fallback) {
    const char* v = std::getenv(var);
    return ((v && v[0] == '/') ? fs::path(v) : home_dir() / fallback) / "bswm";
}
} // namespace

fs::path home_dir() { const char* h = std::getenv("HOME"); return (h && *h) ? fs::path(h) : fs::current_path(); }
fs::path config_dir() { return xdg("XDG_CONFIG_HOME", ".config"); }
fs::path data_dir() { return xdg("XDG_DATA_HOME", ".local/share"); }
fs::path cache_dir() { return xdg("XDG_CACHE_HOME", ".cache"); }
fs::path documents_dir() { return home_dir() / "Documents"; }
fs::path pictures_dir() { return home_dir() / "Pictures"; }
fs::path music_dir() { return home_dir() / "Music"; }

bool write_file(const fs::path& path, const std::string& content, bool private_file) {
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    // Follow links so saving through one updates its target instead of replacing the link.
    fs::path target = fs::is_symlink(path, ec) ? fs::weakly_canonical(path, ec) : path;
    if (target.empty()) target = path;
    std::string tmp = target.string() + ".XXXXXX";
    int fd = ::mkstemp(tmp.data());
    if (fd < 0) return false;
    mode_t mode = private_file ? 0600 : 0644;
    struct stat st{};
    if (!private_file && ::stat(target.c_str(), &st) == 0) mode = st.st_mode & 0777;
    bool ok = ::fchmod(fd, mode) == 0;
    size_t off = 0;
    while (ok && off < content.size()) {
        ssize_t n = ::write(fd, content.data() + off, content.size() - off);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) ok = false; else off += (size_t)n;
    }
    ok = ::fsync(fd) == 0 && ok;
    ok = ::close(fd) == 0 && ok;
    if (ok) ok = std::rename(tmp.c_str(), target.c_str()) == 0;
    if (!ok) ::unlink(tmp.c_str());
    return ok;
}

std::optional<std::string> read_file(const fs::path& path, size_t max_bytes) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return std::nullopt;
    auto size = fs::file_size(path, ec);
    if (ec || size > max_bytes) return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::string out((size_t)size, '\0');
    in.read(out.data(), (std::streamsize)size);
    out.resize((size_t)in.gcount());
    return out;
}

std::optional<Json> load_json(const fs::path& path) {
    auto text = read_file(path);
    return text ? Json::parse(*text) : std::nullopt;
}

bool save_json(const fs::path& path, const Json& value) { return write_file(path, value.dump(2) + "\n", true); }

fs::path unused_path(const fs::path& wanted) {
    std::error_code ec;
    if (!fs::exists(wanted, ec)) return wanted;
    for (int i = 2; i < 10000; ++i) {
        fs::path p = wanted.parent_path() / (wanted.stem().string() + " (" + std::to_string(i) + ")" + wanted.extension().string());
        if (!fs::exists(p, ec)) return p;
    }
    return wanted;
}

} // namespace bswm::core
