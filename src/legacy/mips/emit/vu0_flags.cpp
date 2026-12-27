// Who looks at the flags of the vector unit. Every sum and product replaces sixteen MAC flags and four bits of status, and hardly ever does anybody read them; working them out costs as much as a good part of the sum.
// So the text only does it when the program can get from the instruction to a reader without passing another one that replaces them:
//   - `cfc2` of status or MAC, in the same function;
//   - whatever leaves the function: its end, a call, a jump that nobody could follow, a program of the unit, the host. What they read is not known.
// The bits of status that stay, the clip flags (four results are kept, and they move along) and the overflow of the accumulator are not part of this: they are always worked out.
//
// A store does not count, though it may be the register of a device that starts a program of the unit, which could read the flags that macro mode left. Nor does an interrupt: its handler has a context of its own.
#include "emit/vu0.hpp"
#include "nue_legacy/mips/endian.hpp"

#include <set>
#include <vector>

namespace nue::legacy::mips::recomp::vu0 {

namespace {

enum class Effect : uint8_t { none, reads, replaces };

// What an instruction that is no jump does with the flags. `reads` also stands for: hands control to the host.
Effect effect(const Unit& u, const Instruction& i) {
    if (!i.valid || i.descriptor->isTrap || u.config.hooks.count(i.address)) return Effect::reads;
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_syscall: case RABBITIZER_INSTR_ID_cpu_break: case RABBITIZER_INSTR_ID_cpu_add: case RABBITIZER_INSTR_ID_cpu_addi: case RABBITIZER_INSTR_ID_cpu_sub:
    case RABBITIZER_INSTR_ID_cpu_dadd: case RABBITIZER_INSTR_ID_cpu_daddi: case RABBITIZER_INSTR_ID_cpu_dsub: return Effect::reads;
    default: break;
    }
    if (i.op() == 0x10) return i.rs() >= 16 ? Effect::reads : Effect::none;                                    // ei, di, eret, tlb*
    if (i.op() != 0x12) return Effect::none;
    if (vector_operation(i)) return Operation(i).sums() ? Effect::replaces : i.function() == 0x38 || i.function() == 0x39 ? Effect::reads : Effect::none;
    if (i.word & 1) return Effect::reads;                                                                     // .i: a wait
    const unsigned n = i.fs();
    if (i.rs() == 0x02) return n == 16 || n == 17 || n >= 28 ? Effect::reads : Effect::none;                   // cfc2
    if (i.rs() == 0x06) return n == 28 || n == 31 ? Effect::reads : Effect::none;                              // ctc2. To status: it does not write the bits in question
    return Effect::none;
}

// A likely branch that can also not be taken: its slot only runs on the way to the target.
bool skips_its_slot(const Instruction& jump) { return jump.likely() && !jump.always(); }

class Search {
public:
    explicit Search(const Unit& u) : u_(u), begin_(u.function.address), end_(u.function.address + (u.function.size & ~3u)) {}

    bool inside(uint32_t at) const { return at - begin_ < end_ - begin_; }
    Instruction code(uint32_t at) const {
        const ProgramSection& s = u_.program.sections[u_.function.section];
        unsigned char raw[4] = {};
        for (uint32_t k = 0; k < 4; ++k) if (at - s.address + k < s.bytes.size()) raw[k] = s.bytes[at - s.address + k];
        return decode(u_.profile, at, load_guest<uint32_t, false>(raw));                                      // the Emotion Engine is little-endian
    }

    void add(uint32_t at) { todo_.push_back(at); }
    // Adds the places where the program goes on after the slot of the jump. False when nobody knows them, or they are in another function: somebody may read there.
    bool add_ways(const Instruction& jump, bool taken_only) {
        if (jump.links()) return false;
        if (jump.jump_register()) {
            for (const JumpTable& t : u_.function.tables) if (t.jump == jump.address) {
                todo_.insert(todo_.end(), t.targets.begin(), t.targets.end());
                return true;
            }
            return false;
        }
        add(jump.target());
        if (!jump.always() && !taken_only) add(jump.address + 8);
        return true;
    }
    // Follows everything that was added. True when somebody may read.
    bool finds_a_reader() {
        while (!todo_.empty()) {
            const uint32_t at = todo_.back();
            todo_.pop_back();
            if (!inside(at)) return true;
            if (seen_.insert(at).second && step(code(at))) return true;
        }
        return false;
    }

private:
    // One instruction, or a jump with its slot
    bool step(const Instruction& i) {
        if (!i.valid) return true;
        if (!i.transfers()) {
            const Effect e = effect(u_, i);
            if (e == Effect::none) add(i.address + 4);
            return e == Effect::reads;
        }
        if (u_.config.hooks.count(i.address) || i.op() == 0x12 || !inside(i.address + 4)) return true;        // bc2f, bc2t ask the host
        const Instruction slot = code(i.address + 4);
        if (!slot.valid || slot.transfers()) return true;
        const bool likely = skips_its_slot(i);
        if (likely) add(i.address + 8);                                                                       // not taken
        const Effect e = effect(u_, slot);
        return e == Effect::none ? !add_ways(i, likely) : e == Effect::reads;
    }

    const Unit& u_;
    const uint32_t begin_, end_;
    std::set<uint32_t> seen_;
    std::vector<uint32_t> todo_;
};

}  // namespace

bool flags_are_seen(const Unit& u, const Instruction& i) {
    Search search(u);
    if (!search.inside(i.address)) return true;
    bool in_a_slot = false;
    if (search.inside(i.address - 4)) {
        const Instruction before = search.code(i.address - 4);
        in_a_slot = before.valid && before.transfers();
        if (in_a_slot && !search.add_ways(before, skips_its_slot(before))) return true;
    }
    if (!in_a_slot || u.function.labels.count(i.address)) search.add(i.address + 4);                           // a slot that is a label too is also an instruction like the others
    return search.finds_a_reader();
}

}  // namespace nue::legacy::mips::recomp::vu0
