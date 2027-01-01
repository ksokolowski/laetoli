#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
"""Turns the report-only metrics into a gate. Any finding fails unless scripts/metric_allow.txt lists it with a reason.

The first game's tools say a threshold on duplication punishes the refactors they prompt, so the bar isn't a number: each
hit is read, then fixed or written down with why it stays. A line in the allow file is `tool | text in the finding | reason`.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAX_COMMENT_RATIO = 0.25
RATIO_FROM_CODE_LINES = 500   # below this, each file's two licence lines swamp the ratio


def run(tool, *args):
    return subprocess.run([sys.executable, "-I", f"scripts/metrics/{tool}.py", *args], cwd=ROOT, capture_output=True, text=True).stdout


def allowed():
    rules = []
    for line in (ROOT / "scripts/metric_allow.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        parts = [p.strip() for p in line.split("|")]
        if len(parts) != 3 or not parts[2]:
            sys.exit(f"check_metrics: an allow entry needs a reason: {line}")
        rules.append(parts)
    return rules


def findings():
    out = []
    for line in run("clones").splitlines():
        if "dup-lines" in line:
            out.append(("clones", line.strip()))
    shape = run("shape_clones")
    for block in shape.split("\n\n")[1:]:
        if " sites in " in block:
            out.append(("shape_clones", " ".join(block.split())))
    rot = run("comment_rot")
    total = re.search(r"\(total (\d+)\)", rot)
    if not total or int(total[1]):
        out.append(("comment_rot", rot.split("\n\n")[0].replace("\n", " ") + " " + " ".join(rot.split("\n\n")[1].split())))
    ratio = re.search(r"ratio (\d+\.\d+)", rot)
    code = re.search(r"(\d+) code\s+lines", rot)
    if not ratio or not code or (int(code[1]) >= RATIO_FROM_CODE_LINES and float(ratio[1]) > MAX_COMMENT_RATIO):
        out.append(("comment_rot", f"comment ratio above {MAX_COMMENT_RATIO}: {ratio[0] if ratio else '?'}"))
    docs = [str(p.relative_to(ROOT)) for p in sorted(ROOT.glob("*.md")) if p.name != "CLAUDE.md"]
    for line in run("prose_tells", *docs).splitlines():
        if line.startswith("  ") and ":" in line:
            out.append(("prose_tells", line.strip()))
    return out


def main():
    rules = allowed()
    bad = [(t, f) for t, f in findings() if not any(r[0] == t and r[1] in f for r in rules)]
    for tool, finding in bad:
        print(f"{tool}: {finding}")
    if bad:
        print(f"check_metrics: FAIL, {len(bad)} finding(s). Fix each, or allow it with a reason.")
        return 1
    print("check_metrics: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
