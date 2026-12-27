#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
import pathlib, sys
REQUIRED_SPDX = "SPDX-License-Identifier: AGPL-3.0-or-later"
SKIP = {"build", ".git", "ThirdParty"}
missing = [str(p) for p in pathlib.Path(".").rglob("*") if not (SKIP & set(p.parts)) and p.suffix in {".cpp", ".hpp", ".py"} and p.is_file() and REQUIRED_SPDX not in p.read_text(encoding="utf-8", errors="ignore")]
if missing:
    print("Missing SPDX header in:", ", ".join(missing))
    sys.exit(1)
print("All source files verified with AGPL-3.0-or-later SPDX headers.")
