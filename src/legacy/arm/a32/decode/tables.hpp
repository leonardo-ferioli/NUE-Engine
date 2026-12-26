// The rows of the 32-bit tables by name, and the tables.
#pragma once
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

}  // namespace nue::legacy::arm::tool::a32
