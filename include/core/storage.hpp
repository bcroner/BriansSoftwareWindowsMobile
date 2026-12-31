// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include "core/json.hpp"

#include <filesystem>
#include <optional>
#include <string>

namespace bswm::core {

std::filesystem::path home_dir();
std::filesystem::path config_dir();    // ~/.config/bswm
std::filesystem::path data_dir();      // ~/.local/share/bswm
std::filesystem::path cache_dir();     // ~/.cache/bswm
std::filesystem::path documents_dir(); // ~/Documents
std::filesystem::path pictures_dir();  // ~/Pictures
std::filesystem::path music_dir();     // ~/Music

// Writes to a temporary file and renames it, so a crash never leaves half a file.
// Private files are readable by the owner only.
bool write_file(const std::filesystem::path& path, const std::string& content, bool private_file = false);
std::optional<std::string> read_file(const std::filesystem::path& path, size_t max_bytes = 16u << 20);

std::optional<Json> load_json(const std::filesystem::path& path);
bool save_json(const std::filesystem::path& path, const Json& value);

// "name.ext", or "name (2).ext" and so on when that exists.
std::filesystem::path unused_path(const std::filesystem::path& wanted);

} // namespace bswm::core
