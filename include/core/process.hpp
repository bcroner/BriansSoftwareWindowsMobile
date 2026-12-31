// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace bswm::core {

struct ProcessResult { int code{-1}; std::string output; };

// Runs a program without a shell and collects what it prints. Blocks.
ProcessResult run_process(const std::vector<std::string>& argv, const std::atomic<bool>* cancel = nullptr);
// Starts a program in its own session and returns its pid, or -1.
int start_process(const std::vector<std::string>& argv);
// Splits a .desktop Exec line, honoring quotes and dropping %f-style codes.
std::vector<std::string> split_exec(const std::string& line);
bool in_path(const std::string& program);

} // namespace bswm::core
