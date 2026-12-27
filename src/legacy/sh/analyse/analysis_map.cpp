#include "analyse/analysis_map.hpp"

#include <algorithm>

namespace nue::legacy::sh::recomp::discovery {

SectionMap::SectionMap(const Program& p, uint32_t i, const SectionConfig* config)
    : program(p), index(i), profile(p.profile), begin(p.sections[i].address), bytes(uint32_t(p.sections[i].bytes.size())), pages_(bytes / 4096 + 1), roles_(bytes / 2 + 1) {
    if (config) for (const ProgramRange& r : config->not_code) mark(r.address, r.size, kNotCode);
}

const Instruction& SectionMap::at(uint32_t a) const {
    static const Instruction nothing;
    if (!inside(a)) return nothing;
    const uint32_t n = (a - begin) / 2;
    std::unique_ptr<Page>& page = pages_[n / 2048];
    if (!page) {
        page = std::make_unique<Page>();
        const uint32_t first = begin + n / 2048 * 4096;
        for (uint32_t k = 0; k < 2048; ++k) {
            uint16_t word = 0;
            if (!program.read_half(index, first + 2 * k, &word)) break;
            (*page)[k] = isa::decode(first + 2 * k, word, profile);
        }
    }
    return (*page)[n % 2048];
}

uint32_t SectionMap::half(uint32_t a) const {
    return big_endian(profile) ? byte(a) << 8 | byte(a + 1) : byte(a) | byte(a + 1) << 8;
}
uint32_t SectionMap::word(uint32_t a) const {
    return big_endian(profile) ? half(a) << 16 | half(a + 2) : half(a) | half(a + 2) << 16;
}

void SectionMap::mark(uint32_t a, uint32_t n, uint8_t role) {
    // What of the range is in the section. A range of the configuration may begin before it.
    const uint64_t from = std::max<uint64_t>(a, begin), to = std::min<uint64_t>(uint64_t(a) + n, uint64_t(begin) + bytes);
    if (from >= to) return;
    for (uint64_t k = (from - begin) / 2; k <= (to - 1 - begin) / 2; ++k) roles_[size_t(k)] |= role;
}

void SectionMap::forget() {
    for (uint8_t& r : roles_) r &= kNotCode;
}

const char* refused_in_slot(const SectionMap& map, uint32_t slot) {
    if (!map.inside(slot)) return "a delay slot outside of its section";
    if ((map.role(slot) & kNotCode) || map.is_data(slot)) return "data in a delay slot";
    const Instruction& i = map.at(slot);
    if (!i.valid()) return "a delay slot that is no instruction";
    if (i.is(isa::kDelayed)) return "a delayed jump in a delay slot";
    if (i.is(isa::kNotInSlot)) return "a jump or a trap in a delay slot";
    if (map.profile == Profile::sh4 && i.is(isa::kPcRelative)) return "an instruction that counts from the program counter in a delay slot, which the SH-4 refuses";
    return nullptr;
}

// mov.l rN,@-r15 (r8 to r14), sts.l pr,@-r15, add #-N,r15, and on the SH-4 fmov.s frN,@-r15.
bool opens_a_frame(const SectionMap& map, uint32_t a) {
    if (!map.inside(a)) return false;
    const uint32_t w = map.half(a);
    if ((w & 0xFF0F) == 0x2F06) return (w >> 4 & 15) >= 8 && (w >> 4 & 15) <= 14;
    return w == 0x4F22 || (w & 0xFF80) == 0x7F80 || (map.profile == Profile::sh4 && (w & 0xFF0F) == 0xFF0B);
}

bool reads_like_code(const SectionMap& map, uint32_t a, unsigned most) {
    for (unsigned n = 0; n < most; ++n) {
        const Instruction& i = map.at(a);
        if (!i.valid() || (map.role(a) & kNotCode) || map.is_data(a)) return false;
        if (i.is(isa::kDelayed) && refused_in_slot(map, a + 2)) return false;
        if (always_leaves(i)) return true;
        a += length(i);
    }
    return true;
}

}  // namespace nue::legacy::sh::recomp::discovery
