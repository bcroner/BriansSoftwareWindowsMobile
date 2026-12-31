// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "apps/app.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace bswm::apps {

// Shared by BriansWord, BriansSheets and BriansSlides: the list of documents,
// opening, and saving by itself shortly after each change.
class DocumentApp : public App {
public:
    using App::App;
    void open_with(const std::string& path) override;
    bool back() override;
    void hidden() override;
    void update(float dt) override;
    void render() override;

protected:
    [[nodiscard]] virtual const char* suffix() const = 0;   // ".md"
    [[nodiscard]] virtual const char* new_name() const = 0; // "Document"
    [[nodiscard]] virtual const char* glyph() const = 0;
    [[nodiscard]] virtual std::string new_content() const { return ""; }
    [[nodiscard]] virtual bool lists(const std::filesystem::path& p) const;
    // False when the document cannot be edited without losing part of it.
    virtual bool load(const std::string& text) = 0;
    [[nodiscard]] virtual std::string content() const = 0;
    virtual void render_document() = 0;

    void changed() { dirty_ = true; idle_ = 0; }
    bool read_only_{false};

private:
    void scan();
    bool save();
    std::filesystem::path path_;
    bool open_{false}, dirty_{false}, failed_{false};
    float idle_{0};
    std::string error_;
    std::vector<std::filesystem::path> files_;
    bool scanned_{false};
};

} // namespace bswm::apps
