// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <iostream>

inline int g_failures = 0, g_checks = 0;

#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_failures; std::cerr << __FILE__ << ":" << __LINE__ << ": " #x "\n"; } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; auto va = (a); decltype(va) vb = (b); if (!(va == vb)) { ++g_failures; std::cerr << __FILE__ << ":" << __LINE__ << ": " #a "\n  got      " << va << "\n  expected " << vb << "\n"; } } while (0)
#define REPORT(name) (std::cout << name << ": " << g_checks << " checks, " << g_failures << " failed\n", g_failures ? 1 : 0)
