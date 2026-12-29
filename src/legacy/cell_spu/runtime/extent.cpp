// The extent of unknown code. An SPU program has no list of its functions, and its local store does not say where the program ends and other data begins, so the code itself has to:
// from the place where the program came in, along every branch whose target is in the instruction, past every call.
#include "runtime/extent.hpp"
#include "decode/spu_isa.hpp"
#include "runtime/word.hpp"

#include <bitset>
#include <memory>
#include <vector>

namespace nue::legacy::cell_spu {
namespace {
constexpr uint32_t kGap = 0x400;                                        // reached words that are farther apart belong to different pieces: a call into a kernel at the other end

using Words = std::bitset<kLocalStore / 4>;

bool goes_somewhere(const isa::Insn& n) {                               // with the target in the instruction
    const uint16_t uses = isa::info(n.op).uses;
    return (uses & isa::kBranches) && !(uses & isa::kIndirect) && n.op != isa::Op::iret;
}
// Nothing follows it. A call comes back as a rule. Memory that nobody wrote is full of `stop 0`.
bool ends(const isa::Insn& n) {
    const uint16_t uses = isa::info(n.op).uses;
    return ((uses & isa::kAlways) && !(uses & isa::kLinks)) || n.op == isa::Op::illegal || (n.op == isa::Op::stop && n.imm == 0);
}

void reach(const uint8_t* ls, uint32_t pc, const Place& known, Words& reached) {
    std::vector<uint32_t> open{pc};
    while (!open.empty()) {
        uint32_t at = open.back();
        open.pop_back();
        for (;; at = (at + 4) & kCodeMask) {
            if (reached[at / 4] || (at != pc && known.function(at))) break;
            const isa::Insn n = isa::decode(word_at(ls, at));
            const bool last = ends(n);
            if (last && at != pc && !(isa::info(n.op).uses & isa::kBranches)) break;            // no code
            reached.set(at / 4);
            if (goes_somewhere(n)) open.push_back(isa::target(n, at));
            if (last) break;
        }
    }
}
}  // namespace

UnknownCode unknown_code(const uint8_t* ls, uint32_t pc, const Place& known) {
    pc &= kCodeMask;
    const auto reached = std::make_unique<Words>();
    reach(ls, pc, known, *reached);
    uint32_t first = pc, last = pc;
    for (uint32_t at = pc; at >= 4 && first - (at - 4) <= kGap; ) if ((*reached)[(at -= 4) / 4]) first = at;
    for (uint32_t at = pc + 4; at < kLocalStore && at - last <= kGap; at += 4) if ((*reached)[at / 4]) last = at;

    UnknownCode code{{first, last + 4 - first}, {}};
    for (uint32_t at = first; at <= last; at += 4) {
        if (!(*reached)[at / 4]) continue;
        if (code.runs.empty() || code.runs.back().address + code.runs.back().bytes != at) code.runs.push_back({at, 0});
        code.runs.back().bytes += 4;
    }
    return code;
}

uint64_t UnknownCode::identity(const uint8_t* ls) const {
    uint64_t all = 0;
    for (const Extent& run : runs) {
        all = (all ^ code_hash({ls + run.address, run.bytes})) * 0x9E3779B97F4A7C15;            // an odd number of no meaning: the order of the runs counts
        all ^= all >> 32;
    }
    return all;
}

}  // namespace nue::legacy::cell_spu
