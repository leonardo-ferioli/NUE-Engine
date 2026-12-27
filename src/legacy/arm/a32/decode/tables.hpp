// The rows of the 32-bit tables by name, and the tables.
#pragma once
#include "a32/instr.hpp"
#include "decode/matcher.hpp"

namespace nue::legacy::arm::tool::a32 {

#define NAME(x) x,
enum class ArmRow : uint16_t {
#include "decode/names/a32_arm.inc"
};
enum class ThumbRow : uint16_t {
#include "decode/names/a32_thumb.inc"
};
enum class VfpRow : uint16_t {
#include "decode/names/a32_vfp.inc"
};
#undef NAME

const Table& arm_table();
const Table& thumb_table();
const Table& vfp_table();           // asked before arm_table() by the processors that have the unit

// The groups in files of their own: they fill the record from the row and say so. pc, raw, size, thumb and cond are there already. The first came with the ARMv5TE, the
// others only the ARM11 has.
bool decode_dsp(Instr& i, ArmRow row, uint32_t word);           // dsp.cpp
bool decode_media(Instr& i, ArmRow row, uint32_t word);         // media.cpp
bool decode_media(Instr& i, ThumbRow row, uint32_t half);
bool decode_vfp(Instr& i, VfpRow row, uint32_t word);           // vfp.cpp

// What the tables take and the architecture does not define: the rule that a filled record breaks, or null. Not for what decode_media and decode_vfp fill.
const char* refused(const Instr& i, Isa isa);                   // rules.cpp
Instr undefined(const Instr& i, const char* why = nullptr);     // the same place and word, and nothing else

}  // namespace nue::legacy::arm::tool::a32
