#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A level's differences are read from the program's tables, or go in the one descriptor, systems/level_rules.hpp; code never asks which level it is.
set -eu
hits=$(rg -n '\blevel[a-z_]*(\(\))? *(==|!=|<=|>=|<|>) *[0-9]|switch *\( *[a-z_.>-]*level|(0x2d8a|kLevelNumber)\) *(==|!=|<=|>=|<|>)' -g '!level_rules.hpp' src || true)
if [ -n "${hits}" ]; then
    echo "check_no_level_compare: code asks which level it is:" >&2; echo "${hits}" >&2; exit 1
fi
echo "check_no_level_compare: OK"
