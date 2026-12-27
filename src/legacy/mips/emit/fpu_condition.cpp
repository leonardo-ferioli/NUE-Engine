// The branches on the condition of coprocessor 1: bc1f, bc1t, bc1fl, bc1tl, for every processor that has one. The condition is bit 23 of ctx.fcr31 in all three contexts.
//
// On the PSP a branch directly behind the comparison comes too early: it sees the condition from before the comparison (recorded on a console, hrydgard/pspautotests tests/cpu/fpu/fpu_branch_hazard). Compilers
// put an instruction between them, hand-written code need not. Both instructions ask compare_before_branch() and are written accordingly (ops/fpu.hpp). What the VR4300 does there is not known, its manual only
// forbids it, and it gets the new condition; the R5900 too.
#include "emit/groups.hpp"
#include "nue_legacy/mips/endian.hpp"

namespace nue::legacy::mips::recomp {

static Instruction instruction_at(const Unit& u, uint32_t address) {
    const ProgramSection& s = u.program.sections[u.function.section];
    unsigned char raw[4] = {};
    for (uint32_t k = 0; k < 4; ++k) if (address - s.address + k < s.bytes.size()) raw[k] = s.bytes[address - s.address + k];
    return decode(u.profile, address, big_endian(u.profile) ? load_guest<uint32_t, true>(raw) : load_guest<uint32_t, false>(raw));
}

// Whether the instruction at `address` is a comparison and the next one in memory a branch on its condition that runs right after it. In the delay slot of a conditional branch it does when that one is not taken;
// behind any other delay slot the program goes on elsewhere first.
bool compare_before_branch(const Unit& u, uint32_t address) {
    const uint32_t begin = u.function.address, end = begin + u.function.size;
    if (u.profile != Profile::allegrex || address < begin || address + 8 > end) return false;
    const Instruction compare = instruction_at(u, address), branch = instruction_at(u, address + 4);
    if (!compare.valid || compare.op() != 0x11 || compare.rs() != 0x10 || compare.function() < 0x30) return false;
    if (!branch.valid || branch.op() != 0x11 || branch.rs() != 0x08) return false;
    if (address == begin) return true;
    const Instruction before = instruction_at(u, address - 4);
    return !before.valid || !before.transfers() || (before.branch() && !before.likely() && !before.links() && !before.always());
}

bool condition_fpu(Unit& u, const Instruction& i, std::string* out) {
    if (i.op() != 0x11 || i.rs() != 0x08 || i.rt() > 3) return false;
    const bool when = (i.rt() & 1) != 0;                                                                    // bc1f 0, bc1t 1, bc1fl 2, bc1tl 3
    if (i.address != u.function.address && compare_before_branch(u, i.address - 4)) *out = std::string(when ? "" : "!") + "ops::fpu::condition_behind_compare(ctx)";
    else *out = when ? "(ctx.fcr31 & 0x800000u) != 0" : "(ctx.fcr31 & 0x800000u) == 0";
    return true;
}

}  // namespace nue::legacy::mips::recomp
