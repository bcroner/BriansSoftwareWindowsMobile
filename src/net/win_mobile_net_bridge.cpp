// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "net/win_mobile_net_bridge.hpp"
#include "core/text.hpp"

#include <chrono>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#if defined(__linux__)
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace bswm::net {

namespace {

std::mutex g_lock; // bs_net keeps its state in globals
bs_net_nic_ops_t g_card{};
bool g_running = false;

// A second check on the lengths written inside a packet, which bs_net also checks:
// anything that claims to be longer than it is, or has IP options, is dropped here.
int checked_recv(void* buf, uint32_t max) {
    int n = g_card.recv_frame(buf, max);
    if (n <= 0) return 0;
    auto* f = static_cast<const uint8_t*>(buf);
    if (n > (int)max || n < 14) return 0;
    if (f[12] != 0x08 || f[13] != 0x00) return n;
    int ip_total = n >= 34 ? (f[16] << 8) | f[17] : 0;
    if (n < 34 || f[14] != 0x45 || ip_total < 20 || ip_total > n - 14) return 0;
    if (f[20] & 0x3F || f[21]) return 0; // a fragment
    if (f[23] == 6) {
        int header = n >= 54 ? (f[46] >> 4) * 4 : 0;
        if (header < 20 || 20 + header > ip_total) return 0;
    }
    if (f[23] == 17 && ip_total < 28) return 0;
    return 14 + ip_total;
}

#if defined(__linux__)
int g_tap = -1;
int tap_send(const void* p, uint32_t n) { return (int)::write(g_tap, p, n); }
int tap_recv(void* p, uint32_t n) { ssize_t r = ::read(g_tap, p, n); return r > 0 ? (int)r : 0; }
void tap_mac(uint8_t m[6]) { const uint8_t v[6] = {0x02, 0x42, 0x53, 0x57, 0x4D, 0x01}; std::memcpy(m, v, 6); }
#endif
void log_line(const char* s) { std::fputs(s, stderr); }

// Real time limits, however fast this computer polls.
uint32_t clock_ms() {
    using namespace std::chrono;
    return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

} // namespace

void BriansNet::start(const bs_net_nic_ops_t& card) {
    std::lock_guard<std::mutex> l(g_lock);
    g_card = card;
    bs_net_nic_ops_t ops = card;
    ops.recv_frame = checked_recv;
    if (!ops.now_ms) ops.now_ms = clock_ms;
    bs_net_init(&ops);
    g_running = true;
}

bool BriansNet::open_tap(const std::string& name, std::string& error) {
#if defined(__linux__)
    if (name.empty() || name.size() >= IFNAMSIZ) { error = "Bad interface name"; return false; }
    int fd = ::open("/dev/net/tun", O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { error = std::strerror(errno); return false; }
    ifreq r{};
    r.ifr_flags = IFF_TAP | IFF_NO_PI;
    std::memcpy(r.ifr_name, name.c_str(), name.size());
    if (::ioctl(fd, TUNSETIFF, &r) < 0) { error = std::strerror(errno); ::close(fd); return false; }
    g_tap = fd;
    start({tap_send, tap_recv, tap_mac, log_line, clock_ms});
    return true;
#else
    (void)name;
    (void)log_line;
    error = "TAP networking needs Linux";
    return false;
#endif
}

bool BriansNet::running() { std::lock_guard<std::mutex> l(g_lock); return g_running; }

std::string BriansNet::address() {
    std::lock_guard<std::mutex> l(g_lock);
    char b[20] = "";
    if (g_running) bs_net_format_ip(bs_net_get_config()->local_ip, b);
    return b;
}

BriansNet::Page BriansNet::get(const std::string& url) {
    Page page;
    if (!core::starts_with(url, "http://")) { page.error = "Only http addresses work here"; return page; }
    std::string rest = url.substr(7);
    rest = rest.substr(0, rest.find('#'));
    size_t cut = rest.find_first_of("/?");
    std::string host = rest.substr(0, cut), path = cut == std::string::npos ? "/" : rest.substr(cut);
    if (path[0] == '?') path = "/" + path;
    if (core::ends_with(host, ":80")) host.resize(host.size() - 3);
    bool label_ok = !host.empty() && host.size() <= 200 && host.find(':') == std::string::npos;
    for (const auto& l : core::split(host, '.')) label_ok = label_ok && !l.empty() && l.size() <= 63;
    bool clean = std::none_of(rest.begin(), rest.end(), [](unsigned char c) { return c <= ' ' || c == 127; });
    if (!label_ok || !clean || host.size() + path.size() > 400) { page.error = "This address is not supported by BriansSoftwareNet"; return page; }

    std::vector<char> buf(1u << 20);
    int n;
    {
        std::lock_guard<std::mutex> l(g_lock);
        if (!g_running) { page.error = "BriansSoftwareNet is not running"; return page; }
        n = bs_net_http_get(host.c_str(), path.c_str(), buf.data(), (int)buf.size());
    }
    if (n == -1) { page.error = "Could not find " + host; return page; }
    if (n == BS_NET_ERR_RESET) { page.error = host + " closed the connection early"; return page; }
    if (n <= 0) { page.error = "No answer from " + host; return page; }
    std::string raw(buf.data(), (size_t)n);
    size_t split_at = raw.find("\r\n\r\n");
    if (!core::starts_with(raw, "HTTP/") || split_at == std::string::npos) { page.error = "The reply was not a web page"; return page; }
    size_t sp = raw.find(' ');
    page.status = std::atoi(raw.c_str() + std::min(sp + 1, raw.size()));
    for (const auto& line : core::split(raw.substr(0, split_at), '\n')) {
        size_t c = line.find(':');
        if (c == std::string::npos) continue;
        std::string k = core::lower(line.substr(0, c));
        if (k == "content-type") page.type = core::trim(line.substr(c + 1));
        if (k == "location") page.location = core::trim(line.substr(c + 1));
    }
    page.body = raw.substr(split_at + 4);
    page.ok = true;
    return page;
}

} // namespace bswm::net
