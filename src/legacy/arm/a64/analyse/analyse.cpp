// The way in, and what a module's memory is for the emitter. The analysis itself is in find.cpp and what stands beside it.
#include "a64/analyse/find.hpp"

namespace nue::legacy::arm::tool::a64 {

bool Image::code(uint64_t offset) const {
    const Segment* const s = program_.find(offset);
    return s && s->execute && offset - s->address < s->bytes.size() && !(offset & 3);
}
bool Image::constant(uint64_t offset, uint64_t bytes) const {
    const Segment* const s = program_.find(offset);
    return s && !s->write && !program_.bytes(offset, bytes).empty();
}
uint64_t Image::read(uint64_t offset, uint32_t bytes) const {
    const std::span<const uint8_t> b = program_.bytes(offset, bytes);
    uint64_t v = 0;
    for (size_t i = b.size(); i-- > 0;) v = v << 8 | b[i];
    return v;
}

Analysis analyse(Unit& unit, const Image&) { return find::Finder(unit).run(); }

}  // namespace nue::legacy::arm::tool::a64
