// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <map>
#include <string>
#include <variant>

#include "formats/sqz.hpp"

namespace core {

struct OpenError {
    std::string file;
    std::string reason;
};

// A file or folder of that name in a folder, in whatever letter case it's there. As named if it isn't.
std::string path_in(const std::string& dir, const std::string& name);

// The player's files, read and decoded once. Whichever known copy of the game they are, what's here is as GOG's release has it.
class GameFiles {
public:
    static std::variant<GameFiles, OpenError> open(const std::string& dir);

    // A packed file's contents, by name without its extension. Only names of the game's own files.
    const formats::Bytes& unpacked(const std::string& name) const { return unpacked_.at(name); }

private:
    std::map<std::string, formats::Bytes> unpacked_;
};

}  // namespace core
