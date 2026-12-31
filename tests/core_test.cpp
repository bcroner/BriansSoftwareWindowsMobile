// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "check.hpp"
#include "core/clock.hpp"
#include "core/expression.hpp"
#include "core/html.hpp"
#include "core/json.hpp"
#include "core/mail.hpp"
#include "core/process.hpp"
#include "core/settings.hpp"
#include "core/sha256.hpp"
#include "core/sheet.hpp"
#include "core/slides.hpp"
#include "core/storage.hpp"
#include "core/tasks.hpp"
#include "core/text.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

using namespace bswm::core;
namespace fs = std::filesystem;

static std::string calc(const std::string& e) { auto r = evaluate(e); return r.ok ? format_number(r.value) : "error: " + r.error; }

static void test_text() {
    std::string s = "na\xC3\xAFve\xE2\x82\xAC";
    pop_utf8(s);
    CHECK_EQ(s, "na\xC3\xAFve");
    CHECK_EQ(sanitize_utf8("a\xFF" "b"), "a\xEF\xBF\xBD" "b");
    CHECK_EQ(sanitize_utf8("\xC0\xAF"), "\xEF\xBF\xBD\xEF\xBF\xBD"); // overlong slash
    CHECK_EQ(sanitize_utf8("\xE2\x82"), "\xEF\xBF\xBD\xEF\xBF\xBD"); // cut short
    CHECK_EQ(normalize_phone_number(" +1 (714) 555-0199 "), "+17145550199");
    CHECK_EQ(normalize_phone_number("*#06#"), "*#06#");
    CHECK_EQ(normalize_phone_number("555; reboot"), "");
    CHECK_EQ(normalize_phone_number("5+5"), "");
    CHECK_EQ(normalize_phone_number("+"), "");
    CHECK_EQ(url_encode("a b&c/\xC3\xA9"), "a%20b%26c%2F%C3%A9");
    CHECK_EQ(preview("one\ntwo"), "one");
}

static void test_json() {
    auto j = Json::parse(R"({"a":[1,-2.5e2,true,null],"s":"q\"\\\n\u00e9\ud83d\ude00}","o":{}})");
    CHECK(j.has_value());
    if (!j) return;
    CHECK_EQ(j->find("a")->items().size(), (size_t)4);
    CHECK_EQ(j->find("a")->items()[1].as_number(), -250.0);
    CHECK_EQ(j->str("s"), "q\"\\\n\xC3\xA9\xF0\x9F\x98\x80}");
    auto again = Json::parse(j->dump(2));
    CHECK(again && again->dump() == j->dump());
    for (const char* bad : {"", "{", "[1,]", "{\"a\"}", "tru", "\"\\x\"", "1 2", "[1", "nan"}) CHECK(!Json::parse(bad));
    CHECK(!Json::parse(std::string(100000, '[')));
    CHECK_EQ(Json::parse(R"({"n":1e300})")->integer("n", 0, 5, 1), 5);
}

static void test_expression() {
    CHECK_EQ(calc("1+2*3"), "7");
    CHECK_EQ(calc("(1+2)*3"), "9");
    CHECK_EQ(calc("2^3^2"), "512");
    CHECK_EQ(calc("-2^2"), "-4");
    CHECK_EQ(calc("2^-1"), "0.5");
    CHECK_EQ(calc("200×10%"), "20");
    CHECK_EQ(calc("9÷2"), "4.5");
    CHECK_EQ(calc("√16+π*0"), "4");
    CHECK_EQ(calc("0.1+0.2"), "0.3");
    CHECK_EQ(calc("1.5e3"), "1500");
    CHECK_EQ(calc("round(2.345,2)"), "2.35");
    CHECK_EQ(calc("if(2>1,10,20)"), "10");
    CHECK_EQ(calc("max(1,5,3)-min(4,2)"), "3");
    CHECK_EQ(calc("mod(0-7,3)"), "2");
    for (const char* bad : {"", "1+", "(1", "1)", "1/0", "2 3", "1..2", "foo", "foo(1)", "sqrt(0-1)", "0x10", "9^9^9^9", "ln(0)", "$"}) CHECK(!evaluate(bad).ok);
    CHECK(!evaluate(std::string(100000, '(')).ok);
    CHECK(!evaluate(std::string(100000, '-') + "1").ok);
}

static void test_sheet() {
    Sheet s;
    CHECK(s.from_csv("Item,Qty\r\n\"a, \"\"b\"\"\",2\r\nc,3\r\nTotal,=SUM(B2:B3)\r\n,=B4*2\r\n"));
    CHECK_EQ(s.raw(0, 1), "a, \"b\"");
    CHECK_EQ(s.display(1, 3), "5");
    CHECK_EQ(s.display(1, 4), "10");
    s.set(1, 1, "10");
    CHECK_EQ(s.display(1, 4), "26");
    Sheet copy;
    CHECK(copy.from_csv(s.to_csv()));
    CHECK_EQ(copy.to_csv(), s.to_csv());
    s.set(2, 0, "=C2");
    s.set(2, 1, "=C1");
    CHECK_EQ(s.display(2, 0).substr(0, 1), "#");
    s.set(3, 0, "=D1");
    CHECK_EQ(s.display(3, 0), "#Circular reference");
    s.set(4, 0, "=A1+1");
    CHECK_EQ(s.display(4, 0), "#A1 is text");
    s.set(4, 1, "=ZZ9");
    CHECK_EQ(s.display(4, 1), "#Unknown name ZZ9");
    // A running total down every row
    Sheet t;
    t.set(0, 0, "1");
    for (int r = 1; r < Sheet::kMaxRows; ++r) t.set(0, r, "=A" + std::to_string(r) + "+1");
    CHECK_EQ(t.display(0, Sheet::kMaxRows - 1), "1000");
    // The same upwards goes deeper than allowed, and must say so rather than crash.
    Sheet u;
    for (int r = 0; r < Sheet::kMaxRows - 1; ++r) u.set(0, r, "=A" + std::to_string(r + 2) + "+1");
    CHECK_EQ(u.display(0, 0), "#Too many steps");
    std::string wide(40, ',');
    CHECK(!Sheet().from_csv(wide + "x\n"));
}

static std::string flat(const HtmlPage& p) {
    std::string o;
    for (const auto& b : p.blocks) {
        o += b.kind == HtmlBlock::Kind::Heading ? "H:" : b.kind == HtmlBlock::Kind::Item ? "I:" : b.kind == HtmlBlock::Kind::Rule ? "R:" : b.kind == HtmlBlock::Kind::Preformatted ? "P:" : "T:";
        for (const auto& r : b.runs) o += r.href.empty() ? r.text : "[" + r.text + "](" + r.href + ")";
        o += "|";
    }
    return o;
}

static void test_html() {
    auto p = parse_html("<!doctype html><html><head><title>A &amp; B</title><style>p{}</style></head><body><h1>Hi</h1><p>one <b>two</b>\n three <a href='/x?a=1&amp;b=2'>link</a>.</p><script>if(a<b)</script><ul><li>x<li><p>y</p></ul><hr><pre>a\n  b</pre>");
    CHECK_EQ(p.title, "A & B");
    CHECK_EQ(flat(p), "H:Hi|T:one two three [link](/x?a=1&b=2).|I:x|I:y|R:|P:a\n  b|");
    CHECK_EQ(flat(parse_html("a < b <!-- x > --> c")), "T:a < b c|");
    CHECK_EQ(flat(parse_html("<a href=\"p?q='x'>1\">go</a>")), "T:[go](p?q='x'>1)|");
    for (const char* odd : {"<", "<a", "<a href=", "<a href='", "<!--", "<script>", "<title>", "</", "<head>", "&#x110000;", "&#;", "<p \x01>"}) parse_html(odd);
    CHECK_EQ(decode_entities("&lt;&#65;&#x42;&eacute;&bogus;&"), "<AB\xC3\xA9&bogus;&");
    CHECK_EQ(resolve_url("https://a.org/b/c.html?q#f", "d.html"), "https://a.org/b/d.html");
    CHECK_EQ(resolve_url("https://a.org/b/c", "../x/./y"), "https://a.org/x/y");
    CHECK_EQ(resolve_url("https://a.org", "/z"), "https://a.org/z");
    CHECK_EQ(resolve_url("https://a.org/b", "//c.net/d"), "https://c.net/d");
    CHECK_EQ(resolve_url("https://a.org/b?x", "?y"), "https://a.org/b?y");
    CHECK_EQ(resolve_url("https://a.org/b", "mailto:x@y.z"), "mailto:x@y.z");
    CHECK_EQ(resolve_url("https://a.org/b", "/w/Foo:Bar"), "https://a.org/w/Foo:Bar");
    CHECK_EQ(address_to_url("example.com/a", "S"), "https://example.com/a");
    CHECK_EQ(address_to_url("what is 3.5", "S"), "Swhat%20is%203.5");
    CHECK_EQ(address_to_url("localhost:80", "S"), "https://localhost:80");
}

static void test_mail() {
    CHECK_EQ(encode_base64("Hello!!"), "SGVsbG8hIQ==");
    CHECK_EQ(decode_base64("SGVs\r\nbG8hIQ=="), "Hello!!");
    CHECK_EQ(decode_header("=?utf-8?Q?Caf=C3=A9_au?= =?UTF-8?B?IGxhaXQ=?= ok"), "Caf\xC3\xA9 au lait ok");
    CHECK_EQ(decode_header("=?iso-8859-1?q?=E9?="), "\xC3\xA9");
    auto m = parse_message("From: \"A\" <a@b.c>\r\nSubject: long\r\n subject\r\nMessage-ID: <1@x>\r\nContent-Type: multipart/mixed; boundary=\"XX\"\r\n\r\npreamble\r\n--XX\r\nContent-Type: multipart/alternative; boundary=YY\r\n\r\n--YY\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\nCaf=C3=A9 =\r\nopen\r\n--YY\r\nContent-Type: text/html\r\n\r\n<p>no</p>\r\n--YY--\r\n--XX\r\nContent-Type: application/pdf\r\nContent-Disposition: attachment; filename=\"a.pdf\"\r\n\r\nJVBE\r\n--XX--\r\n");
    CHECK_EQ(m.subject, "long subject");
    CHECK_EQ(m.message_id, "<1@x>");
    CHECK_EQ(m.body, "Caf\xC3\xA9 open\n[Attachment: a.pdf]");
    CHECK_EQ(parse_message("Content-Type: text/html\r\n\r\n<p>Hi <b>you</b></p>").body, "Hi you");
    parse_message("Content-Type: multipart/mixed; boundary=\"");
    parse_message("Content-Type: multipart/mixed; boundary=a\r\n\r\n--a");
    auto r = parse_recipients("\"Last, First\" <x@y.z>, q@r.s; bad, <evil@a.b\r\nBcc: z@z.z>");
    CHECK_EQ(r.size(), (size_t)2);
    MailAccount a;
    a.address = "me@x.org";
    std::string raw = build_message(a, "x@y.z", "Caf\xC3\xA9\r\nBcc: evil@e.e", "line one\nline two", "", "D", "<i@x>");
    CHECK(raw.find("\r\nBcc:") == std::string::npos);
    auto back = parse_message(raw);
    CHECK_EQ(back.subject, "Caf\xC3\xA9  Bcc: evil@e.e");
    CHECK_EQ(back.body, "line one\nline two");
    std::string longs;
    for (int i = 0; i < 60; ++i) longs += "\xE2\x82\xAC";
    CHECK_EQ(parse_message(build_message(a, "x@y.z", longs, "", "", "D", "I")).subject, longs);
}

static void test_clock() {
    setenv("TZ", "America/Los_Angeles", 1);
    tzset();
    auto at = [](int y, int mo, int d, int h, int mi) { std::tm t{}; t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_isdst = -1; return std::mktime(&t); };
    Alarm a;
    a.hour = 7; a.minute = 30;
    CHECK_EQ(next_ring(a, at(2026, 12, 31, 6, 0)), at(2026, 12, 31, 7, 30));
    CHECK_EQ(next_ring(a, at(2026, 12, 31, 7, 30)), at(2027, 1, 1, 7, 30));
    a.days = 1u << 1; // Mondays; 2026-12-31 is a Thursday
    CHECK_EQ(next_ring(a, at(2026, 12, 31, 6, 0)), at(2027, 1, 4, 7, 30));
    CHECK_EQ(next_ring(a, at(2027, 1, 4, 7, 30)), at(2027, 1, 11, 7, 30));
    a.days = 0;
    CHECK_EQ(next_ring(a, at(2026, 10, 31, 12, 0)), at(2026, 11, 1, 7, 30)); // clocks change that night
    a.enabled = false;
    CHECK_EQ(next_ring(a, 0), (std::time_t)0);
    CHECK_EQ(format_duration(3725), "1:02:05");
    CHECK_EQ(format_duration(65.47, true), "01:05.4");
    CHECK_EQ(describe_days(0x3E), "Weekdays");
    CHECK_EQ(format_clock(at(2026, 1, 1, 0, 5), false), "12:05 AM");
    CHECK_EQ(format_clock(at(2026, 1, 1, 0, 5), true), "00:05");
}

static void test_storage(const fs::path& dir) {
    auto f = dir / "sub" / "a.txt";
    CHECK(write_file(f, "one", true));
    struct stat st{};
    ::stat(f.c_str(), &st);
    CHECK_EQ((int)(st.st_mode & 0777), 0600);
    CHECK_EQ(read_file(f).value_or("?"), "one");
    CHECK(!read_file(f, 2));
    CHECK(!read_file(dir));
    fs::create_symlink(f, dir / "link");
    CHECK(write_file(dir / "link", "two"));
    CHECK(fs::is_symlink(dir / "link"));
    CHECK_EQ(read_file(f).value_or("?"), "two");
    CHECK_EQ(unused_path(f).filename().string(), "a (2).txt");
    CHECK(!write_file("/proc/nope/x", "x"));
    size_t files = 0;
    for (const auto& e : fs::directory_iterator(dir / "sub")) { (void)e; ++files; }
    CHECK_EQ(files, (size_t)1); // no temporary files left behind
}

static void test_settings(const fs::path& dir) {
    CHECK_EQ(to_hex(sha256("abc")), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK_EQ(to_hex(sha256("")), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK_EQ(pbkdf2_hex("password", "salt", 2), "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
    Settings s;
    s.load(dir / "settings.json");
    CHECK(s.check_pin("anything"));
    s.set_pin("1234");
    s.accent = 3;
    s.pin_failures = 4;
    CHECK(s.save());
    Settings t;
    t.load(dir / "settings.json");
    CHECK(t.has_pin() && t.check_pin("1234") && !t.check_pin("1235") && !t.check_pin(""));
    CHECK_EQ(t.accent, 3);
    CHECK_EQ(t.pin_failures, 4);
    CHECK(read_file(dir / "settings.json")->find("1234\"") == std::string::npos);
    write_file(dir / "bad.json", "{\"text_scale\":1e9,\"keyboard\":99,\"lock_after_seconds\":-5}");
    Settings u;
    u.load(dir / "bad.json");
    CHECK(u.text_scale <= 1.4f && u.keyboard == KeyboardMode::Never && u.lock_after_seconds == 0);
}

static void test_misc() {
    auto deck = parse_deck("# One\n- a\n* b\ntext\n---\n## Two\n");
    CHECK_EQ(deck.size(), (size_t)2);
    CHECK_EQ(deck[0].title, "One");
    CHECK_EQ(deck[0].lines.size(), (size_t)3);
    CHECK_EQ(deck[1].title, "Two");
    CHECK_EQ(parse_deck("").size(), (size_t)1);
    CHECK_EQ(parse_deck("###").size(), (size_t)1);

    auto v = split_exec("env \"A B\" foo%%bar %U --x");
    CHECK_EQ(v.size(), (size_t)4);
    CHECK_EQ(v[1], "A B");
    CHECK_EQ(v[2], "foo%bar");
    CHECK_EQ(run_process({"sh", "-c", "echo hi; exit 3"}).code, 3);
    CHECK_EQ(run_process({"echo", "$HOME; ls"}).output, "$HOME; ls\n");
    CHECK_EQ(run_process({"/no/such/program"}).code, 127);
    CHECK_EQ(start_process({"no-such-program-x"}), -1);

    int done = 0;
    {
        Tasks t(2);
        for (int i = 0; i < 50; ++i) t.run([&done]() -> Tasks::Done { return [&done] { ++done; }; });
        for (int i = 0; i < 500 && !t.idle(); ++i) { t.drain(); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    }
    CHECK_EQ(done, 50);
}

int main() {
    std::string dir = (fs::temp_directory_path() / "bswm-core-XXXXXX").string();
    if (!mkdtemp(dir.data())) return 1;
    test_text();
    test_json();
    test_expression();
    test_sheet();
    test_html();
    test_mail();
    test_clock();
    test_storage(dir);
    test_settings(dir);
    test_misc();
    fs::remove_all(dir);
    return REPORT("core");
}
