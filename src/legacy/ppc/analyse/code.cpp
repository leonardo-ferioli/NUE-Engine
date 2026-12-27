#include "analyse/code.hpp"

#include <algorithm>

namespace nue::legacy::ppc::tool::analysis {
namespace {
uint32_t load(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
}  // namespace

Code::Code(const Unit& unit) {
    for (const Section& s : unit.program.sections) {
        const uint32_t skipped = (4 - (s.address & 3)) & 3;
        if (!s.execute || s.bytes.size() < size_t(skipped) + 4) continue;
        const size_t words = (s.bytes.size() - skipped) / 4;
        Part p;
        p.begin = s.address + skipped;
        p.end = p.begin + uint32_t(words * 4);
        p.bytes = s.bytes.data() + skipped;
        p.ops.resize(words);
        p.marks.resize(words);
        for (size_t n = 0; n < words; ++n) p.ops[n] = decode(load(p.bytes + n * 4), p.begin + uint32_t(n * 4), *unit.cpu).op;
        parts_.push_back(std::move(p));
    }
    std::sort(parts_.begin(), parts_.end(), [](const Part& a, const Part& b) { return a.begin < b.begin; });
    for (size_t k = 0; k < parts_.size(); ++k)
        for (size_t n = 0; n < parts_[k].ops.size(); ++n) {
            const Op op = parts_[k].ops[n];
            if (op != Op::b && op != Op::bc) continue;
            const Insn i{load(parts_[k].bytes + n * 4), parts_[k].begin + uint32_t(n * 4), op};
            if (!i.link() || unit.linked.contains(i.address)) continue;
            if (const uint32_t to = unit.branch_target(i); to != i.address + 4) mark(to, kCalled);
        }
}

size_t Code::index(uint32_t address) const {
    if (last_ < parts_.size() && address - parts_[last_].begin < parts_[last_].end - parts_[last_].begin) return last_;
    const auto after = std::upper_bound(parts_.begin(), parts_.end(), address, [](uint32_t a, const Part& p) { return a < p.begin; });
    if (after == parts_.begin()) return parts_.size();
    const size_t n = size_t(after - parts_.begin()) - 1;
    if (address >= parts_[n].end) return parts_.size();
    last_ = n;
    return n;
}

uint32_t Code::word(uint32_t address) const {
    const Part* p = part(address);
    return p ? load(p->bytes + ((address - p->begin) & ~3u)) : 0;
}

void Code::mark(uint32_t address, Mark mark) {
    if (const size_t n = index(address); n < parts_.size()) parts_[n].marks[(address - parts_[n].begin) / 4] |= uint8_t(mark);
}

}  // namespace nue::legacy::ppc::tool::analysis
