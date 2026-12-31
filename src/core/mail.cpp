// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/mail.hpp"
#include "core/html.hpp"
#include "core/http.hpp"
#include "core/sha256.hpp"
#include "core/text.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <curl/curl.h>
#include <map>
#include <optional>
#include <sys/select.h>

namespace bswm::core {

namespace {

const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string decode_qp(const std::string& in, bool header) {
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        if (header && in[i] == '_') { out += ' '; continue; }
        if (in[i] != '=') { out += in[i]; continue; }
        if (i + 2 < in.size() && std::isxdigit((unsigned char)in[i + 1]) && std::isxdigit((unsigned char)in[i + 2])) {
            out += (char)std::strtol(in.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else if (i + 1 < in.size() && in[i + 1] == '\n') i += 1;
        else if (i + 2 < in.size() && in[i + 1] == '\r' && in[i + 2] == '\n') i += 2;
        else if (i + 1 == in.size()) break;
        else out += '=';
    }
    return out;
}

std::string to_utf8(const std::string& bytes, const std::string& charset) {
    std::string cs = lower(charset);
    if (cs != "iso-8859-1" && cs != "windows-1252" && cs != "latin1" && cs != "iso-8859-15") return sanitize_utf8(bytes);
    static const unsigned hi[32] = {0x20AC,0xFFFD,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0xFFFD,0x17D,0xFFFD,
        0xFFFD,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0xFFFD,0x17E,0x178};
    std::string out;
    for (unsigned char c : bytes) append_utf8(out, c >= 0x80 && c < 0xA0 ? hi[c - 0x80] : c);
    return out;
}

using Headers = std::map<std::string, std::string>;

Headers parse_headers(const std::string& raw, size_t& body_start) {
    Headers h;
    std::string key;
    size_t p = 0;
    while (p < raw.size()) {
        size_t e = raw.find('\n', p);
        if (e == std::string::npos) e = raw.size();
        std::string line = raw.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        p = std::min(e + 1, raw.size());
        if (line.empty()) break;
        if (line[0] == ' ' || line[0] == '\t') { if (!key.empty()) h[key] += " " + trim(line); continue; }
        size_t c = line.find(':');
        if (c == std::string::npos) { key.clear(); continue; }
        key = lower(line.substr(0, c));
        if (h.count(key)) key.clear(); else h[key] = trim(line.substr(c + 1));
    }
    body_start = p;
    return h;
}

std::string get(const Headers& h, const char* k) { auto it = h.find(k); return it == h.end() ? "" : it->second; }

std::string parameter(const std::string& value, const std::string& name) {
    std::string low = lower(value);
    size_t p = 0;
    while ((p = low.find(name + "=", p)) != std::string::npos) {
        if (p == 0 || low[p - 1] == ';' || low[p - 1] == ' ' || low[p - 1] == '\t') break;
        ++p;
    }
    if (p == std::string::npos) return "";
    p += name.size() + 1;
    if (p < value.size() && value[p] == '"') return value.substr(p + 1, value.find('"', p + 1) - p - 1);
    return trim(value.substr(p, value.find(';', p) - p));
}

// Finds the best readable part: plain text first, then HTML.
bool find_text(const std::string& part, std::string& plain, std::string& html, int depth) {
    size_t start = 0;
    Headers h = parse_headers(part, start);
    std::string body = part.substr(start);
    std::string type = get(h, "content-type"), kind = lower(type.substr(0, type.find(';')));
    if (kind.empty()) kind = "text/plain";
    if (starts_with(kind, "multipart/") && depth < 10) {
        std::string b = parameter(type, "boundary");
        if (b.empty()) return false;
        std::string mark = "--" + b;
        size_t p = body.find(mark);
        while (p != std::string::npos) {
            p += mark.size();
            if (body.compare(p, 2, "--") == 0) break;
            size_t line = body.find('\n', p);
            if (line == std::string::npos) break;
            size_t next = body.find("\n" + mark, line);
            find_text(body.substr(line + 1, next == std::string::npos ? next : next - line - 1), plain, html, depth + 1);
            p = next == std::string::npos ? next : next + 1;
        }
        return true;
    }
    if (starts_with(lower(get(h, "content-disposition")), "attachment")) {
        std::string name = parameter(get(h, "content-disposition"), "filename");
        plain += "\n[Attachment: " + sanitize_utf8(decode_header(name.empty() ? kind : name)) + "]\n";
        return true;
    }
    if (kind != "text/plain" && kind != "text/html") return false;
    std::string enc = lower(trim(get(h, "content-transfer-encoding")));
    if (enc == "base64") body = decode_base64(body);
    else if (enc == "quoted-printable") body = decode_qp(body, false);
    body = to_utf8(body, parameter(type, "charset"));
    (kind == "text/html" ? html : plain) += body;
    return true;
}

// IMAP over a TLS socket that libcurl opens and checks.
class Imap {
public:
    explicit Imap(const std::atomic<bool>* cancel) : cancel_(cancel) {}
    ~Imap() { if (c_) curl_easy_cleanup(c_); }

    bool open(const MailAccount& a) {
        c_ = curl_easy_init();
        if (!c_) { error = "Could not start the network"; return false; }
        std::string url = "https://" + a.imap_host + ":" + std::to_string(a.imap_port);
        trust_custom_ca(c_);
        curl_easy_setopt(c_, CURLOPT_URL, url.c_str());
        curl_easy_setopt(c_, CURLOPT_CONNECT_ONLY, 1L);
        curl_easy_setopt(c_, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(c_, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c_, CURLOPT_SSL_ENABLE_ALPN, 0L);
        CURLcode rc = curl_easy_perform(c_);
        if (rc != CURLE_OK) { error = curl_easy_strerror(rc); return false; }
        curl_easy_getinfo(c_, CURLINFO_ACTIVESOCKET, &sock_);
        std::string hello;
        if (!line(hello)) return false;
        if (!starts_with(hello, "* OK")) { error = "The mail server refused the connection"; return false; }
        std::vector<std::string> r;
        if (!command("LOGIN " + quote(a.user) + " " + quote(a.password), r)) {
            if (error.empty() || starts_with(error, "NO")) error = "Sign-in failed. Check the user name and password.";
            return false;
        }
        return true;
    }
    // Each reply keeps its literals inline, so a FETCH is one entry.
    bool command(const std::string& cmd, std::vector<std::string>& replies) {
        if (cmd.find_first_of("\r\n") != std::string::npos) { error = "That contains a line break"; return false; }
        std::string tag = "b" + std::to_string(++n_);
        if (!send(tag + " " + cmd + "\r\n")) return false;
        size_t total = 0;
        while (true) {
            std::string r;
            if (!line(r)) return false;
            while (!r.empty() && r.back() == '}') {
                size_t b = r.rfind('{');
                if (b == std::string::npos) break;
                size_t n = (size_t)std::strtoull(r.c_str() + b + 1, nullptr, 10);
                if (n > (12u << 20)) { error = "A message is too large"; return false; }
                std::string lit, rest;
                if (!exactly(n, lit) || !line(rest)) return false;
                r += "\n" + lit + rest;
            }
            if (starts_with(r, tag + " ")) {
                error = r.substr(tag.size() + 1);
                bool ok = starts_with(error, "OK");
                if (ok) error.clear();
                return ok;
            }
            total += r.size();
            if (total > (64u << 20)) { error = "The mail server sent too much"; return false; }
            replies.push_back(std::move(r));
        }
    }
    std::string error;

private:
    static std::string quote(const std::string& s) {
        std::string o = "\"";
        for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; }
        return o + "\"";
    }
    bool wait(bool write) {
        for (int i = 0; i < 100; ++i) {
            if (cancel_ && *cancel_) { error = "Cancelled"; return false; }
            fd_set f;
            FD_ZERO(&f);
            if (sock_ < 0 || sock_ >= FD_SETSIZE) { error = "Too many open files"; return false; }
            FD_SET(sock_, &f);
            timeval tv{0, 200000};
            if (::select((int)sock_ + 1, write ? nullptr : &f, write ? &f : nullptr, nullptr, &tv) > 0) return true;
        }
        error = "The mail server stopped answering";
        return false;
    }
    bool send(const std::string& s) {
        size_t off = 0;
        while (off < s.size()) {
            size_t n = 0;
            CURLcode rc = curl_easy_send(c_, s.data() + off, s.size() - off, &n);
            if (rc == CURLE_AGAIN) { if (!wait(true)) return false; continue; }
            if (rc != CURLE_OK) { error = curl_easy_strerror(rc); return false; }
            off += n;
        }
        return true;
    }
    bool fill() {
        char b[16384];
        while (true) {
            size_t n = 0;
            CURLcode rc = curl_easy_recv(c_, b, sizeof b, &n);
            if (rc == CURLE_AGAIN) { if (!wait(false)) return false; continue; }
            if (rc != CURLE_OK || n == 0) { error = "The mail server closed the connection"; return false; }
            buf_.append(b, n);
            return true;
        }
    }
    bool line(std::string& out) {
        size_t e;
        while ((e = buf_.find("\r\n")) == std::string::npos) {
            if (buf_.size() > (1u << 20)) { error = "The mail server sent something unexpected"; return false; }
            if (!fill()) return false;
        }
        out = buf_.substr(0, e);
        buf_.erase(0, e + 2);
        return true;
    }
    bool exactly(size_t n, std::string& out) {
        while (buf_.size() < n) if (!fill()) return false;
        out = buf_.substr(0, n);
        buf_.erase(0, n);
        return true;
    }

    const std::atomic<bool>* cancel_;
    CURL* c_{nullptr};
    curl_socket_t sock_{-1};
    std::string buf_;
    int n_{0};
};

std::string clean_header(std::string s) {
    std::replace_if(s.begin(), s.end(), [](char c) { return c == '\r' || c == '\n'; }, ' ');
    return s;
}

} // namespace

std::string decode_base64(const std::string& in) {
    std::string out;
    unsigned acc = 0;
    int bits = 0;
    for (char c : in) {
        const char* at = c ? std::strchr(kB64, c) : nullptr;
        if (!at) continue;
        acc = (acc << 6) | (unsigned)(at - kB64);
        bits += 6;
        if (bits >= 8) { bits -= 8; out += (char)(acc >> bits); acc &= (1u << bits) - 1; }
    }
    return out;
}

std::string encode_base64(const std::string& in) {
    std::string out;
    for (size_t i = 0; i < in.size(); i += 3) {
        unsigned v = (unsigned char)in[i] << 16;
        if (i + 1 < in.size()) v |= (unsigned)(unsigned char)in[i + 1] << 8;
        if (i + 2 < in.size()) v |= (unsigned char)in[i + 2];
        out += kB64[v >> 18];
        out += kB64[(v >> 12) & 63];
        out += i + 1 < in.size() ? kB64[(v >> 6) & 63] : '=';
        out += i + 2 < in.size() ? kB64[v & 63] : '=';
    }
    return out;
}

std::string decode_header(const std::string& v) {
    std::string out;
    size_t p = 0;
    bool after_word = false;
    while (p < v.size()) {
        size_t s = v.find("=?", p);
        size_t q1 = s == std::string::npos ? s : v.find('?', s + 2);
        size_t q2 = q1 == std::string::npos ? q1 : v.find('?', q1 + 1);
        size_t e = q2 == std::string::npos ? q2 : v.find("?=", q2 + 1);
        if (e == std::string::npos) { out += v.substr(p); break; }
        std::string gap = v.substr(p, s - p);
        if (!(after_word && trim(gap).empty())) out += gap;
        std::string cs = v.substr(s + 2, q1 - s - 2), data = v.substr(q2 + 1, e - q2 - 1);
        char enc = (char)std::toupper((unsigned char)v[q1 + 1]);
        out += to_utf8(enc == 'B' ? decode_base64(data) : decode_qp(data, true), cs);
        p = e + 2;
        after_word = true;
    }
    return sanitize_utf8(out);
}

MailMessage parse_message(const std::string& raw) {
    MailMessage m;
    size_t start = 0;
    Headers h = parse_headers(raw, start);
    m.from = decode_header(get(h, "from"));
    m.to = decode_header(get(h, "to"));
    m.subject = decode_header(get(h, "subject"));
    m.date = decode_header(get(h, "date"));
    m.message_id = get(h, "message-id");
    std::string plain, html;
    find_text(raw, plain, html, 0);
    m.body = trim(plain);
    // A message whose only plain text is an attachment note still has its HTML to show.
    if (!html.empty() && (m.body.empty() || starts_with(m.body, "[Attachment:"))) m.body = trim(html_to_text(html) + "\n\n" + m.body);
    m.body.erase(std::remove(m.body.begin(), m.body.end(), '\r'), m.body.end());
    return m;
}

std::vector<std::string> parse_recipients(const std::string& to) {
    std::vector<std::string> out;
    std::string item;
    bool quoted = false;
    auto put = [&] {
        size_t a = item.rfind('<'), b = item.rfind('>');
        std::string addr = trim(a != std::string::npos && b != std::string::npos && b > a ? item.substr(a + 1, b - a - 1) : item);
        size_t at = addr.find('@');
        if (at != std::string::npos && at > 0 && at + 1 < addr.size() && addr.find_first_of(" \r\n<>\"") == std::string::npos) out.push_back(addr);
        item.clear();
    };
    for (char c : to) {
        if (c == '"') quoted = !quoted;
        if (!quoted && (c == ',' || c == ';')) put(); else item += c;
    }
    put();
    return out;
}

std::string build_message(const MailAccount& a, const std::string& to, const std::string& subject, const std::string& body,
                          const std::string& in_reply_to, const std::string& date, const std::string& id) {
    auto ascii = [](const std::string& s) { return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x80; }); };
    // An encoded word may hold 45 bytes at most, and never part of a character.
    auto encode = [&](const std::string& raw) {
        std::string s = clean_header(raw);
        if (ascii(s)) return s;
        std::string out, chunk;
        for (size_t i = 0; i < s.size();) {
            size_t n = 1;
            while (i + n < s.size() && ((unsigned char)s[i + n] & 0xC0) == 0x80) ++n;
            if (chunk.size() + n > 42) { out += "=?UTF-8?B?" + encode_base64(chunk) + "?=\r\n "; chunk.clear(); }
            chunk.append(s, i, n);
            i += n;
        }
        return out + "=?UTF-8?B?" + encode_base64(chunk) + "?=";
    };
    std::string rcpt;
    for (const auto& r : parse_recipients(to)) rcpt += (rcpt.empty() ? "" : ",\r\n ") + r;
    std::string m = "From: <" + clean_header(a.address) + ">\r\nTo: " + rcpt + "\r\nSubject: " + encode(subject) + "\r\nDate: " + date + "\r\nMessage-ID: " + id + "\r\n";
    if (!in_reply_to.empty()) m += "In-Reply-To: " + clean_header(in_reply_to) + "\r\nReferences: " + clean_header(in_reply_to) + "\r\n";
    m += "MIME-Version: 1.0\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n";
    std::string crlf;
    for (char c : body) { if (c == '\r') continue; if (c == '\n') crlf += '\r'; crlf += c; }
    std::string b64 = encode_base64(crlf);
    for (size_t i = 0; i < b64.size(); i += 76) m += b64.substr(i, 76) + "\r\n";
    return m;
}

MailResult fetch_inbox(const MailAccount& a, int newest, const std::atomic<bool>* cancel) {
    MailResult res;
    Imap im(cancel);
    std::vector<std::string> r;
    if (!im.open(a) || !im.command("EXAMINE INBOX", r)) { res.error = im.error; return res; }
    long exists = 0;
    for (const auto& l : r) if (starts_with(l, "* ") && ends_with(l, " EXISTS")) exists = std::atol(l.c_str() + 2);
    if (exists > 0) {
        r.clear();
        // The first 256 KB of each message holds the text of nearly all of them.
        long first = std::max(1L, exists - newest + 1);
        if (!im.command("FETCH " + std::to_string(first) + ":" + std::to_string(exists) + " (UID FLAGS BODY.PEEK[]<0.262144>)", r)) { res.error = im.error; return res; }
        for (const auto& l : r) {
            size_t open = l.find("{"), nl = l.find('\n');
            if (l.find(" FETCH ") == std::string::npos || open == std::string::npos || nl == std::string::npos) continue;
            size_t len = (size_t)std::strtoull(l.c_str() + open + 1, nullptr, 10);
            MailMessage m = parse_message(l.substr(nl + 1, len));
            std::string meta = l.substr(0, open) + (nl + 1 + len < l.size() ? l.substr(nl + 1 + len) : "");
            if (size_t u = meta.find("UID "); u != std::string::npos) m.uid = std::to_string(std::strtoull(meta.c_str() + u + 4, nullptr, 10));
            m.seen = lower(meta).find("\\seen") != std::string::npos;
            res.messages.push_back(std::move(m));
        }
        std::reverse(res.messages.begin(), res.messages.end());
    }
    r.clear();
    im.command("LOGOUT", r);
    res.ok = true;
    return res;
}

bool mark_seen(const MailAccount& a, const std::string& uid, std::string& error, const std::atomic<bool>* cancel) {
    Imap im(cancel);
    std::vector<std::string> r;
    bool ok = im.open(a) && im.command("SELECT INBOX", r) && im.command("UID STORE " + uid + " +FLAGS.SILENT (\\Seen)", r);
    error = im.error;
    return ok;
}

bool send_mail(const MailAccount& a, const std::string& to, const std::string& subject, const std::string& body,
               const std::string& in_reply_to, std::string& error, const std::atomic<bool>* cancel) {
    auto rcpt = parse_recipients(to);
    if (rcpt.empty()) { error = "Enter an email address to send to"; return false; }
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    gmtime_r(&now, &tm);
    char date[64];
    std::strftime(date, sizeof date, "%a, %d %b %Y %H:%M:%S +0000", &tm);
    std::string domain = a.address.substr(std::min(a.address.size(), a.address.find('@') + 1));
    struct Up { std::string data; size_t off{0}; } up{build_message(a, to, subject, body, in_reply_to, date, "<" + random_hex(12) + "@" + clean_header(domain) + ">")};
    CURL* c = curl_easy_init();
    if (!c) { error = "Could not start the network"; return false; }
    // 465 is TLS from the start; other ports begin in the clear and must upgrade.
    std::string url = std::string(a.smtp_port == 465 ? "smtps://" : "smtp://") + a.smtp_host + ":" + std::to_string(a.smtp_port);
    std::string from = "<" + clean_header(a.address) + ">";
    curl_slist* list = nullptr;
    for (const auto& x : rcpt) list = curl_slist_append(list, ("<" + x + ">").c_str());
    char err[CURL_ERROR_SIZE] = "";
    trust_custom_ca(c);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_USE_SSL, (long)CURLUSESSL_ALL);
    curl_easy_setopt(c, CURLOPT_USERNAME, a.user.c_str());
    curl_easy_setopt(c, CURLOPT_PASSWORD, a.password.c_str());
    curl_easy_setopt(c, CURLOPT_MAIL_FROM, from.c_str());
    curl_easy_setopt(c, CURLOPT_MAIL_RCPT, list);
    curl_easy_setopt(c, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 90L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, err);
    curl_easy_setopt(c, CURLOPT_READDATA, &up);
    curl_easy_setopt(c, CURLOPT_READFUNCTION, +[](char* p, size_t s, size_t n, void* u) -> size_t {
        auto* x = static_cast<Up*>(u);
        size_t k = std::min(s * n, x->data.size() - x->off);
        std::memcpy(p, x->data.data() + x->off, k);
        x->off += k;
        return k;
    });
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, (void*)cancel);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, +[](void* u, curl_off_t, curl_off_t, curl_off_t, curl_off_t) -> int {
        auto* f = static_cast<const std::atomic<bool>*>(u);
        return f && f->load() ? 1 : 0;
    });
    CURLcode rc = curl_easy_perform(c);
    curl_slist_free_all(list);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK) error = err[0] ? err : curl_easy_strerror(rc);
    return rc == CURLE_OK;
}

} // namespace bswm::core
