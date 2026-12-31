// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace bswm::core {

struct MailAccount {
    std::string address, user, password;
    std::string imap_host; int imap_port{993};
    std::string smtp_host; int smtp_port{465};
};

struct MailMessage {
    std::string uid, from, to, subject, date, message_id, body;
    bool seen{true};
};

struct MailResult { bool ok{false}; std::string error; std::vector<MailMessage> messages; };

// Always over TLS. Reading a list does not mark messages as read.
MailResult fetch_inbox(const MailAccount& account, int newest, const std::atomic<bool>* cancel = nullptr);
bool mark_seen(const MailAccount& account, const std::string& uid, std::string& error, const std::atomic<bool>* cancel = nullptr);
bool send_mail(const MailAccount& account, const std::string& to, const std::string& subject, const std::string& body,
               const std::string& in_reply_to, std::string& error, const std::atomic<bool>* cancel = nullptr);

// Exposed for tests.
MailMessage parse_message(const std::string& raw);
std::string decode_header(const std::string& value);
std::string decode_base64(const std::string& in);
std::string encode_base64(const std::string& in);
std::string build_message(const MailAccount& account, const std::string& to, const std::string& subject, const std::string& body,
                          const std::string& in_reply_to, const std::string& date, const std::string& message_id);
std::vector<std::string> parse_recipients(const std::string& to);

} // namespace bswm::core
