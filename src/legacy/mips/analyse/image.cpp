#include "analyse/image.hpp"
#include "nue_legacy/mips/endian.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::mips::recomp::analyser {

static constexpr uint32_t kPage = 1024;

static uint32_t load_word(Profile profile, const uint8_t* p) { return big_endian(profile) ? load_guest<uint32_t, true>(p) : load_guest<uint32_t, false>(p); }

Code::Code(const Program& program, uint32_t number) : section(number), profile_(program.profile) {
    const ProgramSection& s = program.sections[number];
    begin = (s.address + 3) & ~3u;
    const uint32_t skipped = begin - s.address;
    const size_t held = std::min(s.bytes.size(), size_t(s.size));
    size_t count = held > skipped ? (held - skipped) / 4 : 0;
    if (begin) count = std::min(count, size_t((0u - begin) >> 2));                        // nothing goes on at address 0
    words_.resize(count);
    for (size_t n = 0; n < count; ++n) words_[n] = load_word(profile_, s.bytes.data() + skipped + n * 4);
    end = begin + uint32_t(count * 4);
    pages_.resize((count + kPage - 1) / kPage);
}

const Instruction& Code::at(uint32_t address) const {
    const uint32_t n = (address - begin) >> 2;
    std::unique_ptr<Instruction[]>& page = pages_[n / kPage];
    if (!page) page = std::make_unique<Instruction[]>(kPage);
    Instruction& i = page[n % kPage];
    if (!i.descriptor) i = decode(profile_, address, words_[n]);
    return i;
}

Image::Image(const Program& p, const Config& c) : program(p), config(c), numbers_(p.sections.size(), -1), relocations_(p.sections.size()) {
    for (uint32_t n = 0; n < p.sections.size(); ++n) if (p.sections[n].code) {
        numbers_[n] = int(code.size());
        code.emplace_back(p, n);
    }
    for (const ProgramImport& i : p.imports) if (i.address) imports_.insert(i.address);
    std::vector<Range> ranges = c.not_code;
    std::sort(ranges.begin(), ranges.end(), [](const Range& a, const Range& b) { return a.address < b.address; });
    for (const Range& r : ranges) {
        const uint64_t last = uint64_t(r.address) + r.size;
        if (!r.size) continue;
        if (!excluded_.empty() && std::prev(excluded_.end())->second >= r.address) { uint64_t& end_of = std::prev(excluded_.end())->second; end_of = std::max(end_of, last); }
        else excluded_[r.address] = last;
    }
    for (const ProgramRelocation& r : p.relocations) if (r.section < p.sections.size() && r.target_section < p.sections.size()) relocations_[r.section].push_back(r);
    for (auto& list : relocations_) std::stable_sort(list.begin(), list.end(), [](const ProgramRelocation& a, const ProgramRelocation& b) { return a.offset < b.offset; });
}

std::vector<unsigned> Image::holders(uint32_t address) const {
    std::vector<unsigned> list;
    for (unsigned n = 0; n < code.size(); ++n) if (code[n].has(address)) list.push_back(n);
    return list;
}

bool Image::excluded(uint32_t address) const {
    const auto after = excluded_.upper_bound(address);
    return after != excluded_.begin() && address < std::prev(after)->second;
}

bool Image::word(uint32_t section, uint32_t address, uint32_t* out) const {
    const ProgramSection& s = program.sections[section];
    const uint32_t at = address - s.address;
    if ((address & 3) || at >= s.bytes.size() || s.bytes.size() - at < 4) return false;
    *out = load_word(program.profile, s.bytes.data() + at);
    return true;
}

bool Image::any_word(uint32_t address, uint32_t* out) const {
    for (uint32_t n = 0; n < program.sections.size(); ++n) if (word(n, address, out)) return true;
    return false;
}

const ProgramRelocation* Image::relocation(uint32_t section, uint32_t address) const {
    const std::vector<ProgramRelocation>& list = relocations_[section];
    const uint32_t offset = address - program.sections[section].address;
    const auto it = std::lower_bound(list.begin(), list.end(), offset, [](const ProgramRelocation& r, uint32_t o) { return r.offset < o; });
    return it != list.end() && it->offset == offset ? &*it : nullptr;
}

bool makes_frame(uint32_t word) {
    const unsigned op = word >> 26;
    return (op == 0x09 || op == 0x19) && (word >> 16 & 0x3FF) == (29u << 5 | 29u) && (word & 0x8000);
}

bool prologue(const Code& code, uint32_t address) {
    static constexpr uint32_t kFirst = 12;                                                // instructions: schedulers put a few of the body between those of the prologue
    static constexpr uint32_t kKept = 0xC0FF0000u;                                        // ra, fp, s0 to s7
    bool frame = false;
    for (uint32_t at = address, n = 0; n < kFirst && code.has(at) && !frame; at += 4, ++n) frame = makes_frame(code.word(at));
    if (!frame) return false;                                                             // most places: decided without decoding anything
    frame = false;
    for (uint32_t at = address, n = 0; n < kFirst && code.has(at); at += 4, ++n) {
        if (makes_frame(code.word(at))) { frame = true; continue; }
        const Instruction& i = code.at(at);
        if (!i.valid || i.transfers()) return false;
        if (!i.descriptor->doesDereference || i.rs() != 29) continue;
        if (!frame) return false;                                                         // the stack of somebody else
        if (i.descriptor->doesStore && i.descriptor->readsRt && (kKept >> i.rt() & 1)) return true;
    }
    return false;
}

}  // namespace nue::legacy::mips::recomp::analyser
