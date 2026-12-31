// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/mail.hpp"
#include "apps/app.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cstdlib>

namespace bswm::apps {

namespace {

class Mail final : public App {
public:
    explicit Mail(AppContext& c) : App(c) {
        if (auto j = core::load_json(file())) {
            a_.address = j->str("address");
            a_.user = j->str("user");
            a_.imap_host = j->str("imap_host");
            a_.imap_port = j->integer("imap_port", 1, 65535, 993);
            a_.smtp_host = j->str("smtp_host");
            a_.smtp_port = j->integer("smtp_port", 1, 65535, 465);
            a_.password = j->str("password");
            keep_ = !a_.password.empty();
        }
        imap_port_ = std::to_string(a_.imap_port);
        smtp_port_ = std::to_string(a_.smtp_port);
        if (keep_) refresh();
    }
    const char* title() const override { return "BriansMail"; }
    int badge() const override { return (int)std::count_if(mail_.begin(), mail_.end(), [](const core::MailMessage& m) { return !m.seen; }); }
    std::string tile_title() const override { return mail_.empty() ? "" : "Inbox (" + std::to_string(badge()) + " new)"; }
    std::string tile_text() const override { return mail_.empty() ? "" : core::preview(mail_[0].from, 40) + "\n" + core::preview(mail_[0].subject, 60); }
    void open_with(const std::string& to) override { to_ = to.substr(0, to.find('?')); subject_.clear(); body_.clear(); reply_id_.clear(); view_ = View::Write; }
    bool back() override {
        if (view_ == View::Inbox || (view_ == View::Account && !signed_in())) return false;
        view_ = View::Inbox;
        return true;
    }
    void update(float dt) override {
        if (!signed_in() || !ready_ || busy_) return;
        if ((wait_ += dt) > (ctx.settings.battery_saver ? 1800.0f : 300.0f)) refresh();
    }

    void render() override {
        if (!signed_in() || !ready_) view_ = View::Account;
        ui::error_text(error_);
        if (busy_) ui::quiet("Working...");
        switch (view_) {
            case View::Account: account(); break;
            case View::Inbox: inbox(); break;
            case View::Read: read(); break;
            case View::Write: write(); break;
        }
    }

private:
    enum class View { Inbox, Account, Read, Write };
    static std::filesystem::path file() { return core::config_dir() / "mail.json"; }
    bool signed_in() const { return !a_.address.empty() && !a_.password.empty() && !a_.imap_host.empty(); }

    void save() {
        auto j = core::Json::object();
        j.set("address", a_.address).set("user", a_.user).set("imap_host", a_.imap_host).set("imap_port", a_.imap_port).set("smtp_host", a_.smtp_host).set("smtp_port", a_.smtp_port);
        if (keep_) j.set("password", a_.password);
        if (!core::save_json(file(), j)) error_ = "Could not save the account";
    }
    void refresh() {
        busy_ = true;
        wait_ = 0;
        const auto* stop = &ctx.tasks.stopping();
        ctx.tasks.run([this, a = a_, stop]() -> core::Tasks::Done {
            auto r = core::fetch_inbox(a, 40, stop);
            return [this, r = std::move(r)] {
                busy_ = false;
                error_ = r.error;
                if (!r.ok) return;
                std::string known = mail_.empty() ? "" : mail_[0].uid;
                bool first = !ready_;
                ready_ = true;
                if (view_ == View::Account) view_ = View::Inbox;
                for (const auto& m : r.messages) {
                    if (first || m.uid == known) break;
                    if (!m.seen) ctx.notifications.notify("BriansMail", core::preview(m.from, 50), core::preview(m.subject), "bswm-mail");
                }
                mail_ = r.messages;
            };
        });
    }
    void account() {
        if (ui::begin_scroll("account")) {
            ui::quiet("Works with any provider that offers IMAP and SMTP. Many need an app password rather than your usual one.");
            if (ui::field("##addr", "Email address", &a_.address)) {
                std::string d = a_.address.substr(std::min(a_.address.size(), a_.address.find('@') + 1));
                if (a_.address.find('@') != std::string::npos && !d.empty()) {
                    a_.user = a_.address;
                    a_.imap_host = d == "outlook.com" || d == "hotmail.com" ? "outlook.office365.com" : d == "icloud.com" ? "imap.mail.me.com" : "imap." + d;
                    a_.smtp_host = d == "outlook.com" || d == "hotmail.com" ? "smtp.office365.com" : d == "icloud.com" ? "smtp.mail.me.com" : "smtp." + d;
                    smtp_port_ = a_.smtp_host == "smtp.office365.com" || a_.smtp_host == "smtp.mail.me.com" ? "587" : "465";
                }
            }
            ui::field("##pw", "Password", &a_.password, -1, ImGuiInputTextFlags_Password);
            ui::field("##user", "User name", &a_.user);
            ui::quiet("Incoming mail server and port");
            ui::field("##ih", "imap.example.com", &a_.imap_host, ImGui::GetContentRegionAvail().x - 90);
            ImGui::SameLine();
            ui::field("##ip", "993", &imap_port_, 82, ImGuiInputTextFlags_CharsDecimal);
            ui::quiet("Outgoing mail server and port");
            ui::field("##sh", "smtp.example.com", &a_.smtp_host, ImGui::GetContentRegionAvail().x - 90);
            ImGui::SameLine();
            ui::field("##sp", "465", &smtp_port_, 82, ImGuiInputTextFlags_CharsDecimal);
            ui::toggle("Stay signed in", &keep_);
            if (keep_) ui::quiet("Your password is saved on this device in a file only your user can read. It is not encrypted.");
            ImGui::BeginDisabled(busy_);
            if (ui::primary_button("Sign in", {-1, 48})) {
                a_.imap_port = std::clamp(std::atoi(imap_port_.c_str()), 1, 65535);
                a_.smtp_port = std::clamp(std::atoi(smtp_port_.c_str()), 1, 65535);
                error_ = signed_in() ? "" : "Enter your address, password and mail server";
                if (error_.empty()) { save(); ready_ = false; mail_.clear(); refresh(); }
            }
            ImGui::EndDisabled();
        }
        ui::end_scroll();
    }
    void inbox() {
        float w = (ImGui::GetContentRegionAvail().x - 16) / 3;
        if (ui::primary_button("Write", {w, 42})) { open_with(""); return; }
        ImGui::SameLine();
        ImGui::BeginDisabled(busy_);
        if (ImGui::Button("Refresh", {w, 42})) refresh();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Sign out", {w, 42})) { a_.password.clear(); keep_ = ready_ = false; mail_.clear(); save(); view_ = View::Account; return; }
        if (mail_.empty() && !busy_) ui::quiet("Your inbox is empty.");
        if (ui::begin_scroll("inbox")) for (size_t i = 0; i < mail_.size(); ++i) {
            auto& m = mail_[i];
            if (ui::row(std::to_string(i).c_str(), (m.seen ? "" : "• ") + m.from, m.subject.empty() ? "(no subject)" : m.subject)) {
                current_ = m;
                view_ = View::Read;
                if (!m.seen) {
                    m.seen = true;
                    const auto* stop = &ctx.tasks.stopping();
                    ctx.tasks.run([a = a_, uid = m.uid, stop]() -> core::Tasks::Done { std::string e; core::mark_seen(a, uid, e, stop); return {}; });
                }
            }
        }
        ui::end_scroll();
    }
    void read() {
        ImGui::TextWrapped("%s", current_.subject.empty() ? "(no subject)" : current_.subject.c_str());
        ui::quiet("From " + current_.from + "\n" + current_.date);
        if (ui::begin_scroll("body", 56)) { ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(current_.body.empty() ? "(no text)" : current_.body.c_str()); ImGui::PopTextWrapPos(); }
        ui::end_scroll();
        if (ui::primary_button("Reply", {-1, 46})) {
            auto r = core::parse_recipients(current_.from);
            open_with(r.empty() ? "" : r[0]);
            subject_ = core::starts_with(core::lower(current_.subject), "re:") ? current_.subject : "Re: " + current_.subject;
            reply_id_ = current_.message_id;
            std::string quoted;
            for (const auto& l : core::split(current_.body, '\n')) quoted += "> " + l + "\n";
            body_ = "\n\n" + current_.from + " wrote:\n" + quoted;
        }
    }
    void write() {
        ui::field("##to", "To", &to_);
        ui::field("##subject", "Subject", &subject_);
        ImGui::InputTextMultiline("##body", &body_, {-1, -56}, ImGuiInputTextFlags_WordWrap);
        ImGui::BeginDisabled(busy_);
        if (ui::primary_button("Send", {-1, 46})) {
            busy_ = true;
            error_.clear();
            const auto* stop = &ctx.tasks.stopping();
            ctx.tasks.run([this, a = a_, to = to_, s = subject_, b = body_, id = reply_id_, stop]() -> core::Tasks::Done {
                std::string e;
                bool ok = core::send_mail(a, to, s, b, id, e, stop);
                return [this, ok, e] { busy_ = false; error_ = ok ? "" : "Not sent. " + e; if (ok) { view_ = View::Inbox; ctx.status("Mail sent"); } };
            });
        }
        ImGui::EndDisabled();
    }

    View view_{View::Inbox};
    core::MailAccount a_;
    std::string imap_port_, smtp_port_, error_, to_, subject_, body_, reply_id_;
    bool keep_{false}, busy_{false}, ready_{false};
    float wait_{0};
    std::vector<core::MailMessage> mail_;
    core::MailMessage current_;
};

} // namespace

std::unique_ptr<App> make_mail(AppContext& c) { return std::make_unique<Mail>(c); }

} // namespace bswm::apps
