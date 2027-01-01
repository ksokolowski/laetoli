#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
"""docs/FRAME_LOOP.md's list against run_frame's calls, in order. The list is a contract, and a document that's drifted is worse than none."""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
doc = re.findall(r"^\d+\. `(\w+)`", (ROOT / "docs/FRAME_LOOP.md").read_text(), re.M)
source = (ROOT / "src/systems/frame.cpp").read_text()
body = source[source.index("Step run_frame("):]
body = body[body.index("{"):body.index("\n}\n")]
code = re.findall(r"\b(\w+)\(s(?:,|\))", body)
if doc != code:
    for i, (want, have) in enumerate(zip(doc, code)):
        if want != have:
            print(f"check_frame_loop: step {i + 1}: the document says {want}, the code {have}", file=sys.stderr)
            break
    print(f"check_frame_loop: FAIL, {len(doc)} in the document and {len(code)} in the code", file=sys.stderr)
    sys.exit(1)
print(f"check_frame_loop: OK, {len(code)} phases")
