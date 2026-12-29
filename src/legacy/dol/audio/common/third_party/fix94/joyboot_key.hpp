// The first word that a console sends to a Game Boy Advance whose boot ROM waits for a program on the cable: how long the program is, what the logo does meanwhile, a sum, and
// a mask over it all. Taken from calckey() in source/main.c of gba-link-cable-rom-sender, commit 615f39ae6674df1736ae8d92fa7f655fff65386e
// (https://github.com/FIX94/gba-link-cable-rom-sender), and altered for NUE Engine: the colours are an argument instead of a constant (0x1C there), a program shorter than
// 0x200 bytes counts as one of that length, and the word has the order of the console instead of being turned round for the transfer.
//
// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: Copyright (C) 2018 FIX94
// The text of the licence is in LICENSE, next to this file.
#pragma once
#include <cstdint>

namespace nue::legacy::dol::audio {

inline uint32_t joyboot_key(uint32_t bytes, uint32_t colours) {
    const uint32_t count = bytes > 0x200 ? (bytes - 0x200) >> 3 : 0;
    const uint32_t fields = (count & 0x3F80) << 1 | (count & 0x4000) << 2 | (count & 0x7F) | (colours & 0x7F) << 17;
    const uint32_t sum = (fields >> 8) + (fields >> 16) + fields;
    const uint32_t word = sum << 24 | fields | 0x80808080;
    return word ^ (word & 0x200 ? 0x6F646573u : 0x6177614Bu);
}

}  // namespace nue::legacy::dol::audio
