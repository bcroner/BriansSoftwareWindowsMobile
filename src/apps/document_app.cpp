// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "apps/document_app.hpp"
#include "core/storage.hpp"
#include "core/text.hpp"
#include "ui/widgets.hpp"

#include <algorithm>

namespace fs = std::filesystem;

namespace bswm::apps {

bool DocumentApp::lists(const fs::path& p) const { return core::ends_with(core::lower(p.filename().string()), suffix()); }

void DocumentApp::scan() {
    scanned_ = true;
    files_.clear();
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(core::documents_dir(), ec)) if (e.is_regular_file(ec) && lists(e.path())) files_.push_back(e.path());
    std::sort(files_.begin(), files_.end());
}

void DocumentApp::open_with(const std::string& p) {
    if (open_ && dirty_ && !save()) return; // never drop unsaved work
    error_.clear();
    auto text = core::read_file(p, 4u << 20);
    if (!text) { open_ = false; error_ = "Could not open this file. It may be larger than 4 MB."; return; }
    std::string clean = core::sanitize_utf8(*text);
    path_ = p;
    // A file that is not plain text would be damaged by saving it back.
    bool exact = clean == *text;
    read_only_ = !load(clean) || !exact;
    open_ = true;
    dirty_ = failed_ = false;
}

bool DocumentApp::save() {
    if (read_only_) { dirty_ = false; return true; }
    failed_ = !core::write_file(path_, content());
    if (!failed_) dirty_ = false;
    else error_ = "Could not save " + core::sanitize_utf8(path_.filename().string());
    idle_ = 0;
    return !failed_;
}

void DocumentApp::update(float dt) { if (open_ && dirty_ && (idle_ += dt) > (failed_ ? 10.0f : 1.5f)) save(); }

bool DocumentApp::back() {
    if (!open_) return false;
    if (dirty_ && !save()) return true;
    open_ = scanned_ = false;
    error_.clear();
    return true;
}

void DocumentApp::hidden() { if (open_ && dirty_) save(); scanned_ = false; }

void DocumentApp::render() {
    ui::error_text(error_);
    if (open_) {
        ui::quiet(core::sanitize_utf8(path_.filename().string()) + (read_only_ ? "  (read only)" : failed_ ? "  (not saved)" : dirty_ ? "  ..." : "  Saved"));
        render_document();
        return;
    }
    if (!scanned_) scan();
    if (ui::primary_button("New", {-1, 46})) {
        // Numbered by hand: ".slides.md" has to stay whole at the end.
        fs::path p = core::documents_dir() / (std::string(new_name()) + suffix());
        for (int i = 2; fs::exists(p); ++i) p = core::documents_dir() / (std::string(new_name()) + " (" + std::to_string(i) + ")" + suffix());
        if (core::write_file(p, new_content())) open_with(p.string()); else error_ = "Could not create a file in Documents";
        return;
    }
    ui::quiet(files_.empty() ? "Nothing in Documents yet." : "In Documents");
    std::string pick;
    if (ui::begin_scroll("docs")) for (const auto& f : files_) if (ui::row(f.filename().c_str(), core::sanitize_utf8(f.filename().string()), "", glyph())) pick = f.string();
    ui::end_scroll();
    if (!pick.empty()) open_with(pick);
}

} // namespace bswm::apps
