#include "a32/decode/tables.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {
uint32_t arm_index(uint32_t w) { return (w >> 4 & 15) | (w >> 16 & 0xFF0); }          // bits 27 to 20 and 7 to 4
uint32_t thumb_index(uint32_t w) { return w >> 8 & 0xFF; }
}  // namespace

const Table& arm_table() {
    static const Table table(by_precision({
#define INST(since, op, name, pattern) make_row(uint32_t(ArmRow::op), Since::since, name, pattern),
#include "third_party/dynarmic/a32_arm.inc"
#undef INST
    }), arm_index, 4096);
    return table;
}
const Table& thumb_table() {
    static const Table table({
#define INST(since, op, name, pattern) make_row(uint32_t(ThumbRow::op), Since::since, name, pattern),
#include "third_party/dynarmic/a32_thumb.inc"
#undef INST
    }, thumb_index, 256);
    return table;
}
const Table& vfp_table() {
    static const Table table(by_precision({
#define INST(since, op, name, pattern) make_row(uint32_t(VfpRow::op), Since::since, name, pattern),
#include "third_party/dynarmic/a32_vfp.inc"
#undef INST
    }), arm_index, 4096);
    return table;
}

}  // namespace nue::legacy::arm::tool::a32
