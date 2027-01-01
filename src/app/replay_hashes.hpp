// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// A run's keys played again without a window, each page's hash written (--replay-hashes): what the gates compare, with the shots,
// the scene check and the pickup trace they ask for.
#pragma once

#include "app/key_log.hpp"
#include "app/options.hpp"
#include "app/session.hpp"

namespace app {

// 0 if every page's hash, and each shot and check asked for, was written and passed.
int replay_to_hashes(Session& game, const KeyLog& keys, const Options& o);

}  // namespace app
