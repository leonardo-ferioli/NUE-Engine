// The executable words of a module, and what each of them does to the flow of control: worked out once for all, because every question of the analysis begins there.
#pragma once
#include "a64/analyse/function.hpp"

#include <functional>

namespace nue::legacy::arm::tool::a64::find {

enum class Flow : uint8_t {
    Next,               // on to the next word
    Branch, Either,     // b; b.cond, cbz, cbnz, tbz, tbnz
    Call, CallBy,       // bl, blr
    Jump, Return,       // br, ret
    Stop,               // brk, udf (a word of zeros is one)
    Bad,                // no instruction of this processor
    Data,               // inside code, and the loader or [[data]] says it is none
    None,               // not in an executable segment of the file
};

class Code {
public:
    struct Region {
        uint32_t begin = 0, end = 0;
        size_t first = 0;                                               // the number of its first word among all
        std::vector<uint32_t> words;
        std::vector<Flow> flows;
    };
    Code(const Program& program, const std::map<uint64_t, uint64_t>& data);

    const std::vector<Region>& regions() const { return regions_; }
    size_t count() const { return count_; }
    const Region* region(int64_t offset) const {
        for (const Region& r : regions_) if (offset >= int64_t(r.begin) && offset < int64_t(r.end)) return &r;
        return nullptr;
    }
    bool has(int64_t offset) const { return !(offset & 3) && region(offset); }
    uint32_t word(int64_t offset) const { const Region* const r = region(offset); return r ? r->words[size_t(offset - r->begin) / 4] : 0; }
    Flow flow(int64_t offset) const { const Region* const r = offset & 3 ? nullptr : region(offset); return r ? r->flows[size_t(offset - r->begin) / 4] : Flow::None; }
    // Can code go there? A stop can: `brk` is what a compiler writes for the impossible case.
    bool runs(int64_t offset) const { const Flow f = flow(offset); return f != Flow::None && f != Flow::Data && f != Flow::Bad; }
    size_t number(uint32_t offset) const { const Region* const r = region(offset); return r ? r->first + (offset - r->begin) / 4 : count_; }
private:
    std::vector<Region> regions_;
    size_t count_ = 0;
};

// Where a branch or bl at `offset` goes. Only for the words whose Flow is Branch, Either or Call.
int64_t branch_target(uint32_t offset, uint32_t word);
// Words that linkers and assemblers put between functions.
bool padding(uint32_t word);

// Calls work(index, worker) for each index below count, on as many threads as the machine has. A worker's number is below workers(). An exception of one ends the rest and
// comes out here.
unsigned workers();
void parallel(size_t count, const std::function<void(size_t index, unsigned worker)>& work);

}  // namespace nue::legacy::arm::tool::a64::find
