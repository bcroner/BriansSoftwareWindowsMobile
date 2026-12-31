// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "core/html.hpp"
#include "core/text.hpp"

#include <cctype>
#include <cstdlib>
#include <map>
#include <set>

namespace bswm::core {

namespace {

std::string attribute(const std::string& tag, const std::string& name) {
    size_t p = 0;
    while (p < tag.size() && !std::isspace((unsigned char)tag[p])) ++p;
    while (p < tag.size()) {
        while (p < tag.size() && (std::isspace((unsigned char)tag[p]) || tag[p] == '/')) ++p;
        size_t s = p;
        while (p < tag.size() && tag[p] != '=' && !std::isspace((unsigned char)tag[p])) ++p;
        std::string key = lower(std::string_view(tag).substr(s, p - s)), val;
        while (p < tag.size() && std::isspace((unsigned char)tag[p])) ++p;
        if (p < tag.size() && tag[p] == '=') {
            ++p;
            while (p < tag.size() && std::isspace((unsigned char)tag[p])) ++p;
            if (p < tag.size() && (tag[p] == '"' || tag[p] == '\'')) {
                char q = tag[p++];
                size_t e = tag.find(q, p);
                if (e == std::string::npos) e = tag.size();
                val = tag.substr(p, e - p);
                p = e < tag.size() ? e + 1 : e;
            } else {
                size_t b = p;
                while (p < tag.size() && !std::isspace((unsigned char)tag[p])) ++p;
                val = tag.substr(b, p - b);
            }
        }
        if (key == name) return decode_entities(val);
        if (p == s) ++p;
    }
    return "";
}

struct Builder {
    HtmlPage page;
    HtmlBlock cur;
    std::string href;
    bool pre{false};
    bool space{false}; // a space is owed before the next word

    void text(const std::string& raw) {
        std::string t = decode_entities(raw), out;
        if (pre) out = t;
        else for (char c : t) {
            if (std::isspace((unsigned char)c)) { space = true; continue; }
            if (space && (!out.empty() || !cur.runs.empty())) out += ' ';
            space = false;
            out += c;
        }
        if (out.empty()) return;
        // The space before a link is not part of the link.
        if (!pre && out[0] == ' ' && !cur.runs.empty() && cur.runs.back().href.empty()) { cur.runs.back().text += ' '; out.erase(0, 1); }
        if (!cur.runs.empty() && cur.runs.back().href == href) cur.runs.back().text += out;
        else cur.runs.push_back({out, href});
    }
    void end_block(HtmlBlock::Kind next = HtmlBlock::Kind::Paragraph) {
        bool any = false;
        for (auto& r : cur.runs) any = any || !trim(r.text).empty();
        if (any) page.blocks.push_back(std::move(cur));
        cur = {};
        cur.kind = pre ? HtmlBlock::Kind::Preformatted : next;
        space = false;
    }
};

} // namespace

std::string decode_entities(const std::string& s) {
    static const std::map<std::string, unsigned> named = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '}, {"copy", 0xA9}, {"reg", 0xAE},
        {"trade", 0x2122}, {"mdash", 0x2014}, {"ndash", 0x2013}, {"hellip", 0x2026}, {"lsquo", 0x2018}, {"rsquo", 0x2019},
        {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"bull", 0x2022}, {"middot", 0xB7}, {"laquo", 0xAB}, {"raquo", 0xBB}, {"deg", 0xB0},
        {"pound", 0xA3}, {"euro", 0x20AC}, {"yen", 0xA5}, {"cent", 0xA2}, {"sect", 0xA7}, {"times", 0xD7}, {"eacute", 0xE9},
        {"egrave", 0xE8}, {"agrave", 0xE0}, {"aacute", 0xE1}, {"iacute", 0xED}, {"oacute", 0xF3}, {"uacute", 0xFA}, {"ntilde", 0xF1},
        {"uuml", 0xFC}, {"ouml", 0xF6}, {"auml", 0xE4}, {"szlig", 0xDF}, {"ccedil", 0xE7}, {"larr", 0x2190}, {"rarr", 0x2192}};
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { out += s[i]; continue; }
        size_t e = s.find(';', i);
        if (e == std::string::npos || e - i > 10) { out += '&'; continue; }
        std::string name = s.substr(i + 1, e - i - 1);
        if (name.size() > 1 && name[0] == '#') {
            bool hex = name[1] == 'x' || name[1] == 'X';
            append_utf8(out, (unsigned)std::strtoul(name.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10));
            i = e;
        } else if (auto it = named.find(name); it != named.end()) {
            append_utf8(out, it->second);
            i = e;
        } else out += '&';
    }
    return out;
}

HtmlPage parse_html(const std::string& input) {
    const std::string html = sanitize_utf8(input);
    const std::string low = lower(html);
    static const std::set<std::string> blocks = {"p", "div", "br", "tr", "table", "ul", "ol", "dl", "dt", "dd", "section", "article", "header", "footer",
        "nav", "main", "aside", "form", "blockquote", "figure", "figcaption", "address", "fieldset", "details", "summary", "option", "button"};
    static const std::set<std::string> hidden = {"script", "style", "noscript", "template", "svg", "head"};
    Builder b;
    size_t p = 0;
    while (p < html.size()) {
        size_t lt = html.find('<', p);
        if (lt == std::string::npos) { b.text(html.substr(p)); break; }
        if (lt > p) b.text(html.substr(p, lt - p));
        if (html.compare(lt, 4, "<!--") == 0) {
            size_t e = html.find("-->", lt + 4);
            p = e == std::string::npos ? html.size() : e + 3;
            continue;
        }
        if (lt + 1 >= html.size() || !(std::isalpha((unsigned char)html[lt + 1]) || html[lt + 1] == '/' || html[lt + 1] == '!' || html[lt + 1] == '?')) {
            b.text("<");
            p = lt + 1;
            continue;
        }
        // A > inside a quoted attribute does not end the tag.
        size_t gt = lt + 1;
        for (char q = 0; gt < html.size(); ++gt) {
            char c = html[gt];
            if (q) { if (c == q) q = 0; }
            else if ((c == '"' || c == '\'') && html[gt - 1] == '=') q = c;
            else if (c == '>') break;
        }
        std::string tag = html.substr(lt + 1, gt - lt - 1);
        p = gt < html.size() ? gt + 1 : gt;
        bool close = !tag.empty() && tag[0] == '/';
        size_t n = close ? 1 : 0;
        while (n < tag.size() && std::isalnum((unsigned char)tag[n])) ++n;
        std::string name = lower(std::string_view(tag).substr(close ? 1 : 0, n - (close ? 1 : 0)));

        if (!close && name == "title" && b.page.title.empty()) {
            size_t e = low.find("</title", p);
            if (e == std::string::npos) e = html.size();
            b.page.title = trim(decode_entities(html.substr(p, e - p)));
            p = e;
        } else if (!close && hidden.count(name) && !ends_with(tag, "/")) {
            size_t e = low.find("</" + name, p);
            if (name == "head") {
                // The title is inside the head, and some pages never close it.
                size_t t = low.find("<title", p);
                size_t te = t == std::string::npos ? t : low.find('>', t);
                size_t tc = te == std::string::npos ? te : low.find("</title", te);
                if (tc != std::string::npos && (e == std::string::npos || t < e)) b.page.title = trim(decode_entities(html.substr(te + 1, tc - te - 1)));
                if (e == std::string::npos) e = low.find("<body", p);
                if (e == std::string::npos) e = p;
            }
            p = e == std::string::npos ? html.size() : e;
        } else if (name == "a") {
            b.href = close ? "" : attribute(tag, "href");
        } else if (name == "pre") {
            b.pre = false;
            b.end_block();
            b.pre = !close;
            if (b.pre) b.cur.kind = HtmlBlock::Kind::Preformatted;
        } else if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6') {
            b.end_block(close ? HtmlBlock::Kind::Paragraph : HtmlBlock::Kind::Heading);
        } else if (name == "li") {
            b.end_block(close ? HtmlBlock::Kind::Paragraph : HtmlBlock::Kind::Item);
        } else if (name == "hr") {
            b.end_block();
            b.page.blocks.push_back({HtmlBlock::Kind::Rule, {}});
        } else if (name == "td" || name == "th") {
            b.space = true;
        } else if (name == "img" && !close) {
            std::string alt = attribute(tag, "alt");
            if (!alt.empty()) b.text("[" + alt + "]");
        } else if (blocks.count(name)) {
            // <li><p>text</p></li> stays a list item.
            if (b.pre && name == "br") b.text("\n");
            else if (!(b.cur.runs.empty() && !close)) b.end_block();
        }
    }
    b.end_block();
    return b.page;
}

HtmlPage parse_plain(const std::string& text) {
    HtmlPage page;
    page.blocks.push_back({HtmlBlock::Kind::Preformatted, {{sanitize_utf8(text), ""}}});
    return page;
}

std::string html_to_text(const std::string& html) {
    std::string out;
    for (const auto& b : parse_html(html).blocks) {
        if (b.kind == HtmlBlock::Kind::Rule) out += "----";
        if (b.kind == HtmlBlock::Kind::Item) out += "• ";
        for (const auto& r : b.runs) out += r.text;
        out += b.kind == HtmlBlock::Kind::Item ? "\n" : "\n\n";
    }
    return trim(out);
}

std::string resolve_url(const std::string& base, const std::string& raw) {
    std::string href = trim(raw);
    size_t colon = href.find(':'), stop = href.find_first_of("/?#");
    if (colon != std::string::npos && colon > 0 && (stop == std::string::npos || colon < stop)) return href;
    size_t scheme = base.find("://");
    if (scheme == std::string::npos) return href;
    std::string clean = base.substr(0, base.find('#'));
    if (href.empty()) return clean;
    if (href[0] == '#') return clean + href;
    if (starts_with(href, "//")) return base.substr(0, scheme + 1) + href;
    std::string no_query = clean.substr(0, clean.find('?'));
    if (href[0] == '?') return no_query + href;
    size_t slash = no_query.find('/', scheme + 3);
    std::string origin = no_query.substr(0, slash);
    std::string path = slash == std::string::npos ? "/" : no_query.substr(slash);
    path = href[0] == '/' ? href : path.substr(0, path.rfind('/') + 1) + href;
    std::string tail;
    if (size_t q = path.find_first_of("?#"); q != std::string::npos) { tail = path.substr(q); path.resize(q); }
    std::vector<std::string> out;
    auto parts = split(path, '/');
    for (size_t i = 1; i < parts.size(); ++i) {
        bool last = i + 1 == parts.size();
        if (parts[i] == "..") { if (!out.empty()) out.pop_back(); if (last) out.emplace_back(); }
        else if (parts[i] == ".") { if (last) out.emplace_back(); }
        else out.push_back(parts[i]);
    }
    std::string joined;
    for (auto& s : out) joined += "/" + s;
    return origin + (joined.empty() ? "/" : joined) + tail;
}

std::string address_to_url(const std::string& typed, const std::string& search_prefix) {
    std::string t = trim(typed);
    if (t.empty() || t.find("://") != std::string::npos) return t;
    std::string host = t.substr(0, t.find_first_of("/?:"));
    bool address = t.find(' ') == std::string::npos && (host == "localhost" || (host.find('.') != std::string::npos && host.front() != '.' && host.back() != '.'));
    return address ? "https://" + t : search_prefix + url_encode(t);
}

} // namespace bswm::core
