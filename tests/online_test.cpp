// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

// Web and mail against the servers in online_test.py. Usage: online_test HTTP HTTPS IMAP SMTP
#include "check.hpp"
#include "core/http.hpp"
#include "core/mail.hpp"
#include "core/text.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <curl/curl.h>
#include <thread>

using namespace bswm::core;

int main(int argc, char** argv) {
    if (argc != 5) return 2;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    std::string http = "http://localhost:" + std::string(argv[1]), https = "https://localhost:" + std::string(argv[2]);
    auto r = http_get(https + "/page");
    CHECK_EQ(r.error, "");
    CHECK(r.ok && r.status == 200 && r.body == "<h1>secure</h1>");
    CHECK(starts_with(r.type, "text/html"));
    r = http_get(http + "/redirect");
    CHECK_EQ(r.url, https + "/page");
    CHECK_EQ(http_get(http + "/missing").status, 404L);
    CHECK(!http_get(http + "/file").ok);              // a redirect to file:// is refused
    CHECK(!http_get("file:///etc/passwd").ok);
    CHECK(!http_get(http + "/big", nullptr, 1000).ok); // over the size limit
    CHECK(!http_get("https://127.0.0.2:" + std::string(argv[2])).ok); // the certificate names localhost only
    std::atomic<bool> cancel{false};
    std::thread t([&] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); cancel = true; });
    auto start = std::chrono::steady_clock::now();
    CHECK(!http_get(http + "/slow", &cancel).ok);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(4));
    t.join();

    MailAccount a;
    a.address = a.user = "me@example.org";
    a.password = "p\"w\\d";
    a.imap_host = a.smtp_host = "localhost";
    a.imap_port = std::atoi(argv[3]);
    a.smtp_port = std::atoi(argv[4]);
    auto box = fetch_inbox(a, 2);
    CHECK_EQ(box.error, "");
    CHECK_EQ(box.messages.size(), (size_t)2); // the newest two of three
    if (box.messages.size() == 2) {
        CHECK_EQ(box.messages[0].subject, "Third caf\xC3\xA9");
        CHECK_EQ(box.messages[0].body, "Body {5}\nwith braces) and * stars");
        CHECK_EQ(box.messages[0].uid, "103");
        CHECK(!box.messages[0].seen && box.messages[1].seen);
        std::string e;
        CHECK(mark_seen(a, box.messages[0].uid, e));
        CHECK(fetch_inbox(a, 1).messages.at(0).seen);
    }
    MailAccount bad = a;
    bad.password = "wrong";
    CHECK_EQ(fetch_inbox(bad, 2).error, "Sign-in failed. Check the user name and password.");
    bad.password = "x\r\nb2 DELETE INBOX";
    CHECK(!fetch_inbox(bad, 2).ok);
    std::string e;
    CHECK(send_mail(a, "you@example.org, \"B\" <b@example.org>", "Hello \xE2\x82\xAC", "First\n.\nLast", "<1@x>", e));
    CHECK_EQ(e, "");
    CHECK(!send_mail(a, "nobody", "s", "b", "", e));
    auto sent = parse_message(http_get(http + "/sent").body);
    CHECK_EQ(sent.subject, "Hello \xE2\x82\xAC");
    CHECK_EQ(sent.body, "First\n.\nLast");
    CHECK_EQ(http_get(http + "/recipients").body, "<you@example.org>,<b@example.org>");
    curl_global_cleanup();
    return REPORT("online");
}
