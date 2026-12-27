// What the tests of the 32-bit decoder share: the text of a word as reference.py writes it, and checksums of many of them.
#pragma once
#include "a32/instr.hpp"
#include "tool/unit.hpp"

#include <cstdio>
#include <string>

namespace decode_test {

using namespace nue::legacy::arm;
using namespace nue::legacy::arm::tool;

inline std::string text(const a32::Instr& i) { return i.op == a32::Op::Undefined ? "-" : a32::format(i); }
inline std::string arm_text(uint32_t pc, uint32_t word, Isa isa) { return text(a32::decode_arm(pc, word, isa)); }
inline std::string thumb_text(uint32_t pc, uint32_t half, uint32_t second, Isa isa) { return text(a32::decode_thumb(pc, uint16_t(half), uint16_t(second), isa)); }

inline bool same(const std::string& got, const char* wanted) {
    if (got == wanted) return true;
    std::printf("  \"%s\", and not \"%s\"\n", got.c_str(), wanted);
    return false;
}

inline uint32_t checksum(const std::string& lines) { return crc32(reinterpret_cast<const uint8_t*>(lines.data()), lines.size()); }

// The lines of a block that is not what the reference says: `python -I reference.py thumb 4400` in this folder prints the other side.
inline void show(const char* what, const std::string& lines) {
    static int shown = 0;
    if (++shown <= 4) std::printf("  %s, as NUE reads it:\n%s", what, lines.c_str());
    else std::printf("  %s as well\n", what);
}

}  // namespace decode_test
