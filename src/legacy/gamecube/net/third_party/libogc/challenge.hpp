// The answer that a driver gives when the Broadband Adapter asks who it is. Taken from BBA_Challenge() in libogc/bba.c of libogc, commit
// 635e9e02878dbdc11a5077089e973df33a93fea5 (https://github.com/devkitPro/libogc), and altered for NUE Engine: the revision and the number of the
// device are arguments instead of a variable and a constant of the driver.
//
// SPDX-License-Identifier: Zlib
// SPDX-FileCopyrightText: Copyright fincs, devkitPro
// The text of the licence is in LICENSE.md, next to this file.
#pragma once
#include <cstdint>

namespace nue::legacy::gamecube::bba {

inline uint32_t challenge_answer(uint32_t challenge, uint8_t revision, uint16_t device) {
    const uint32_t device_0 = device >> 8, device_1 = device & 0xFF;
    const uint32_t i0 = challenge >> 24, i1 = challenge >> 16 & 0xFF, i2 = challenge >> 8 & 0xFF, i3 = challenge & 0xFF;
    const uint8_t c0 = uint8_t((i0 + i1 * 0xC1 + 0x18 + revision) ^ (i3 * i2 + 0x90));
    const uint8_t c1 = uint8_t((i1 + i2 + 0x90) ^ (c0 + i0 - 0xC1));
    const uint8_t c2 = uint8_t((i2 + 0xC8) ^ (c0 + ((device_0 + revision * 0x23u) ^ 0x19)));
    const uint8_t c3 = uint8_t((i0 + 0xC1) ^ (i3 + ((device_1 + 0xC8) ^ 0x90)));
    return uint32_t(c0) << 24 | uint32_t(c1) << 16 | uint32_t(c2) << 8 | c3;
}

}  // namespace nue::legacy::gamecube::bba
