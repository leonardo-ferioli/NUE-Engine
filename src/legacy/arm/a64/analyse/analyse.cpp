// This first version knows the functions that the program names and what they call, takes a function to end where the next one begins, and every ret for a return. The
// package arm-a64-analyse adds the unwind tables, gaps, pointers, jump tables, stubs, returns that are not, resume points and spin loops.
#include "a64/analyse/function.hpp"

#include <deque>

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

Analysis analyse(Unit& unit, const Image& image) {
    Analysis out;
    std::map<uint32_t, uint32_t> starts;                                // offset, size when the file says it
    std::deque<uint32_t> wanted;
    const auto want = [&](uint64_t offset, uint64_t size = 0) { if (image.code(offset) && starts.emplace(uint32_t(offset), uint32_t(size)).second) wanted.push_back(uint32_t(offset)); };
    if (unit.program.entry != kNowhere) want(unit.program.entry);
    for (const Function& f : unit.program.functions) if (!f.guess) want(f.address, f.size);
    for (const uint64_t e : unit.options.entries) want(e);
    while (!wanted.empty()) {                                           // what they call, as far as straight decoding goes
        const uint32_t start = wanted.front();
        wanted.pop_front();
        for (uint32_t o = start; image.code(o) && (o == start || !starts.count(o)); o += 4) if (const Insn i = image.instruction(o); i.is(A64Op::BL) && i.target() >= 0) want(uint64_t(i.target()));
    }
    for (auto it = starts.begin(); it != starts.end(); ++it) {
        CodeFunction f;
        f.offset = it->first;
        const auto next = std::next(it);
        uint32_t end = f.offset;
        while (image.code(end) && (next == starts.end() || end < next->first)) end += 4;
        f.size = it->second ? it->second : end - f.offset;
        f.name = fmt::format("{}_{:X}", unit.program.name, f.offset);
        for (uint32_t o = f.offset; o < f.offset + f.size; o += 4) {
            const Insn i = image.instruction(o);
            if (i.is(A64Op::RET)) f.ways[o] = i.field('n') == 30 ? Way::Return : Way::ReturnOrGo;
            else if (i.is(A64Op::BR)) f.ways[o] = Way::Jump;
            else if (const int64_t t = i.target(); !i.is(A64Op::BL) && !i.is(A64Op::ADR) && !i.is(A64Op::ADRP) && f.contains(t)) f.labels.insert(uint32_t(t));
        }
        out.functions[f.offset] = std::move(f);
    }
    return out;
}

}  // namespace nue::legacy::arm::tool::a64
