#include "a32/analyse/function.hpp"

namespace nue::legacy::arm::tool::a32 {

bool Image::code(uint32_t address) const {
    const Segment* const s = program_.find(address);
    return s && s->execute && address - s->address < s->bytes.size();
}
bool Image::constant(uint32_t address, uint32_t bytes) const {
    const Segment* const s = program_.find(address);
    return s && !s->write && !program_.bytes(address, bytes).empty();
}
uint32_t Image::read(uint32_t address, uint32_t bytes) const {
    const std::span<const uint8_t> b = program_.bytes(address, bytes);
    uint32_t v = 0;
    for (size_t i = b.size(); i-- > 0;) v = v << 8 | b[i];
    return v;
}
Instr Image::instruction(uint32_t key) const {
    const uint32_t pc = key & ~1u;
    if (key & 1) {
        if (code(pc)) return decode_thumb(pc, uint16_t(read(pc, 2)), code(pc + 2) ? uint16_t(read(pc + 2, 2)) : uint16_t(0), program_.isa);
    } else if (!(pc & 3) && code(pc)) return decode_arm(pc, read(pc, 4), program_.isa);
    Instr none;
    none.pc = pc;
    none.thumb = key & 1;
    none.size = none.thumb ? 2 : 4;
    return none;
}

}  // namespace nue::legacy::arm::tool::a32
