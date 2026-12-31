#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
"""Every source file in this repository must name its license."""
import pathlib
import subprocess
import sys

SPDX = "SPDX-License-Identifier: AGPL-3.0-or-later"
KINDS = {".c", ".cpp", ".h", ".hpp", ".py", ".sh"}
files = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], check=True, capture_output=True, text=True).stdout.split("\0")
sources = [pathlib.Path(f) for f in files if pathlib.Path(f).suffix in KINDS and pathlib.Path(f).is_file()]
missing = [str(p) for p in sources if SPDX not in p.read_text(encoding="utf-8", errors="ignore")[:1000]]
if missing or not sources:
    print("Missing SPDX header in:", ", ".join(missing) or "(no source files found)")
    sys.exit(1)
print(f"{len(sources)} source files carry the AGPL-3.0-or-later header.")
