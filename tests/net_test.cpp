// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

// Runs BriansSoftwareNet against a pretend network card that answers DHCP, ARP,
// DNS and one web page, and sends some broken packets along the way.
#include "check.hpp"
#include "net/win_mobile_net_bridge.hpp"

#include <cstring>
#include <deque>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;

static std::deque<Bytes> g_in;
static std::string g_request;
static const uint8_t kPhone[6] = {2, 0, 0, 0, 0, 1}, kRouter[6] = {2, 0, 0, 0, 0, 2};
static uint32_t g_seq = 7000;

static void put16(Bytes& b, unsigned v) { b.push_back((uint8_t)(v >> 8)); b.push_back((uint8_t)v); }
static void put32(Bytes& b, uint32_t v) { put16(b, v >> 16); put16(b, v & 0xFFFF); }
static uint32_t get32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static Bytes to_phone() {
    Bytes f;
    f.reserve(1600);
    f.insert(f.end(), kPhone, kPhone + 6);
    f.insert(f.end(), kRouter, kRouter + 6);
    return f;
}
static void checksum(Bytes& f, size_t from, size_t at, uint32_t sum) {
    for (size_t i = from; i < f.size(); ++i) sum += (i - from) % 2 ? f[i] : (uint32_t)f[i] << 8;
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    f[at] = (uint8_t)(~sum >> 8); f[at + 1] = (uint8_t)~sum;
}
static Bytes ip_frame(uint8_t proto, uint32_t src, uint32_t dst, const Bytes& payload) {
    Bytes f = to_phone();
    put16(f, 0x0800);
    f.push_back(0x45); f.push_back(0);
    put16(f, 20 + (unsigned)payload.size());
    put32(f, 0);
    f.push_back(64); f.push_back(proto);
    put16(f, 0);
    put32(f, src); put32(f, dst);
    checksum(f, 14, 24, 0);
    f.insert(f.end(), payload.begin(), payload.end());
    if (proto == 6) checksum(f, 34, 50, 6 + (uint32_t)payload.size() + (src >> 16) + (src & 0xFFFF) + (dst >> 16) + (dst & 0xFFFF));
    return f;
}
static Bytes udp(unsigned sport, unsigned dport, const Bytes& d) { Bytes u; put16(u, sport); put16(u, dport); put16(u, 8 + (unsigned)d.size()); put16(u, 0); u.insert(u.end(), d.begin(), d.end()); return u; }
static Bytes tcp(unsigned dport, uint32_t seq, uint32_t ack, uint8_t flags, const std::string& d) {
    Bytes t;
    put16(t, 80); put16(t, dport); put32(t, seq); put32(t, ack);
    t.push_back(0x50); t.push_back(flags);
    put16(t, 8192); put32(t, 0);
    t.insert(t.end(), d.begin(), d.end());
    return t;
}

static int send_frame(const void* p, uint32_t n) {
    const auto* f = static_cast<const uint8_t*>(p);
    if (n < 42) return -1;
    if (f[12] == 8 && f[13] == 6) {
        Bytes r = to_phone();
        put16(r, 0x0806); put16(r, 1); put16(r, 0x0800); r.push_back(6); r.push_back(4); put16(r, 2);
        r.insert(r.end(), kRouter, kRouter + 6);
        r.insert(r.end(), f + 38, f + 42);
        r.insert(r.end(), f + 22, f + 32);
        g_in.push_back(r);
        return (int)n;
    }
    const uint8_t* l4 = f + 34;
    unsigned dport = l4[2] << 8 | l4[3], sport = l4[0] << 8 | l4[1];
    if (f[23] == 17 && dport == 67) {
        Bytes d(300, 0);
        std::memcpy(d.data(), l4 + 8, 44); // transaction id and hardware address
        d[0] = 2;
        const uint8_t type = l4[8 + 242] == 1 ? 2 : 5; // DISCOVER gets an OFFER, REQUEST an ACK
        const uint8_t yours[4] = {10, 9, 8, 7}, opts[] = {99, 130, 83, 99, 53, 1, type, 3, 4, 10, 9, 8, 1, 6, 4, 10, 9, 8, 3, 54, 4, 10, 9, 8, 1, 255};
        std::memcpy(d.data() + 16, yours, 4);
        std::memcpy(d.data() + 236, opts, sizeof opts);
        g_in.push_back(ip_frame(17, 0x0A090801, 0xFFFFFFFF, udp(67, 68, d)));
    } else if (f[23] == 17 && dport == 53) {
        Bytes d(l4 + 8, f + n);
        d[2] = 0x81; d[3] = 0x80; d[7] = 1;
        put16(d, 0xC00C); put16(d, 1); put16(d, 1); put32(d, 60); put16(d, 4); put32(d, 0x5DB8D822);
        g_in.push_back(ip_frame(17, 0x0A090803, 0x0A090807, udp(53, sport, d)));
    } else if (f[23] == 6) {
        uint32_t seq = get32(l4 + 4);
        uint8_t flags = l4[13];
        std::string data((const char*)l4 + 20, (const char*)f + n);
        if (flags & 2) {
            // Claims 60000 bytes in a 54-byte frame: reading it would run off the buffer.
            Bytes lie = ip_frame(6, 0x5DB8D822, 0x0A090807, tcp(sport, g_seq, seq + 1, 0x12, ""));
            lie[16] = 0xEA; lie[17] = 0x60; lie[24] = lie[25] = 0;
            uint32_t sum = 0;
            for (size_t i = 14; i < 34; i += 2) sum += (uint32_t)lie[i] << 8 | lie[i + 1];
            while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
            lie[24] = (uint8_t)(~sum >> 8); lie[25] = (uint8_t)~sum;
            g_in.push_back(lie);
            g_in.push_back(Bytes(10, 0xFF));
            g_in.push_back(ip_frame(6, 0x5DB8D822, 0x0A090807, tcp(sport, g_seq++, seq + 1, 0x12, "")));
        } else if (!data.empty()) {
            g_request = data;
            std::string page = "HTTP/1.0 200 OK\r\nContent-Type: text/html\r\n\r\n<h1>Hello from bs_net</h1>";
            uint32_t ack = seq + (uint32_t)data.size();
            g_in.push_back(ip_frame(6, 0x5DB8D822, 0x0A090807, tcp(sport, g_seq, ack, 0x18, page.substr(0, 30))));
            Bytes last = ip_frame(6, 0x5DB8D822, 0x0A090807, tcp(sport, g_seq + 30, ack, 0x19, page.substr(30)));
            last.resize(last.size() + 6); // Ethernet padding must not reach the page
            g_in.push_back(last);
        }
    }
    return (int)n;
}
static int recv_frame(void* out, uint32_t max) {
    if (g_in.empty()) return 0;
    Bytes b = g_in.front();
    g_in.pop_front();
    if (b.size() > max) return 0;
    std::memcpy(out, b.data(), b.size());
    return (int)b.size();
}

int main() {
    using bswm::net::BriansNet;
    CHECK(!BriansNet::get("http://example.com/").ok); // not started yet
    BriansNet::start({send_frame, recv_frame, [](uint8_t m[6]) { std::memcpy(m, kPhone, 6); }, [](const char*) {}, nullptr});
    CHECK(BriansNet::running());
    CHECK_EQ(BriansNet::address(), "10.9.8.7");
    auto p = BriansNet::get("http://example.com/a?b=1#frag");
    CHECK(p.ok);
    CHECK_EQ(p.error, "");
    CHECK_EQ(p.status, 200);
    CHECK_EQ(p.type, "text/html");
    CHECK_EQ(p.body, "<h1>Hello from bs_net</h1>");
    CHECK_EQ(g_request.substr(0, 40), "GET /a?b=1 HTTP/1.0\r\nHost: example.com\r\n");
    // Refused before they reach the fixed-size buffers inside bs_net.
    for (const std::string& bad : {std::string("https://example.com/"), "http://example.com/" + std::string(600, 'a'), "http://" + std::string(70, 'a') + ".com/", std::string("http:///x"), std::string("http://a..b/"), std::string("http://a.b/\r\nX: y"), std::string("http://a.b:8080/")})
        CHECK(!BriansNet::get(bad).ok);
    return REPORT("net");
}
