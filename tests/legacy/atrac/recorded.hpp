// The recorded frames: see the heads of the .inc files.
#pragma once
#include "nue_legacy/atrac/atrac.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace atrac_test {

struct RecordedStream { uint32_t channels; bool joint_stereo; uint32_t frame_bytes, frames; };
#include "recorded_plus.inc"
#include "recorded_three.inc"

inline std::vector<uint8_t> from_base64(std::string_view text) {
    constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> out;
    uint32_t word = 0, bits = 0;
    for (char c : text) {
        const size_t digit = kDigits.find(c);
        if (digit == std::string_view::npos) break;     // the = at the end
        word = word << 6 | static_cast<uint32_t>(digit);
        bits += 6;
        if (bits < 8) continue;
        bits -= 8;
        out.push_back(static_cast<uint8_t>(word >> bits));
    }
    return out;
}

}  // namespace atrac_test
