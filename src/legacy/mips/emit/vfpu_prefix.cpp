// Which prefixes are in force at an instruction, as far as it can be known while the code is written.
//
// vpfxs, vpfxt and vpfxd nearly always stand right before the instruction that uses them. There they write nothing, and their values become constants of that instruction ("folded"). Everywhere else they go to
// ctx.vfpu_control, and whoever uses them reads them there: when a label lies between the two, a call, a jump, an instruction that hands the control registers to somebody. Both sides ask the functions below about the
// same words, so they agree.
//
// What is behind an instruction that uses prefixes is known too: there are none left. So only the first one after a label or a call has to look into the control registers.
#include "emit/vfpu.hpp"

#include "nue_legacy/mips/endian.hpp"

#include <cstdio>

namespace nue::legacy::mips::recomp::vfpu {

namespace {

Instruction instruction_at(const Unit& u, uint32_t address) {
    const ProgramSection& s = u.program.sections[u.function.section];
    unsigned char raw[4] = {};
    for (uint32_t k = 0; k < 4; ++k) if (address - s.address + k < s.bytes.size()) raw[k] = s.bytes[address - s.address + k];
    return decode(u.profile, address, load_guest<uint32_t, false>(raw));
}

// What an instruction means for the prefixes.
enum class Role : uint8_t { nothing, sets, uses, shows };                                 // sets: vpfx*. uses: they are gone after it. shows: somebody may see or change the control registers there

bool names_prefix(unsigned control) { return control < 3; }
Role role_of(const Instruction& i) {
    if (!i.valid) return Role::shows;
    switch (i.op()) {
    case 0x18: case 0x19: case 0x1B: case 0x3C: return Role::uses;
    case 0x34: {
        const unsigned group = i.word >> 16 & 0x3FF;                                      // vmfvc, vmtvc: they use none, but can name the registers
        if (group == 0x50) return names_prefix(vs(i)) ? Role::shows : Role::nothing;
        if (group == 0x51) return names_prefix(vd(i)) ? Role::shows : Role::nothing;
        return Role::uses;
    }
    case 0x37: return (i.word >> 23 & 7) < 6 ? Role::sets : Role::uses;                   // viim and vfim are 6 and 7
    case 0x3F: return i.id == RABBITIZER_INSTR_ID_r4000allegrex_vnop ? Role::nothing : Role::uses;
    case 0x12: return (i.word & 0x80) && names_prefix(i.word & 0x7F) && i.rs() != 0x08 ? Role::shows : Role::nothing;             // mfvc, mtvc
    default: break;
    }
    if (i.descriptor->isTrap || (i.op() == 0x10 && i.rs() >= 16)) return Role::shows;     // the host answers, with the whole context in its hands
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_syscall: case RABBITIZER_INSTR_ID_cpu_break:
    case RABBITIZER_INSTR_ID_cpu_add: case RABBITIZER_INSTR_ID_cpu_addi: case RABBITIZER_INSTR_ID_cpu_sub: return Role::shows;
    default: return Role::nothing;
    }
}
unsigned which(const Instruction& i) { return i.word >> 24 & 3; }                         // of vpfx*: 0 s, 1 t, 2 d
uint32_t value_of(const Instruction& i) { return i.word & (which(i) == 2 ? 0xFFFu : 0xFFFFFu); }

bool transfers(const Instruction& i) { return i.valid && i.transfers(); }
// A place where control can arrive from somewhere else than the instruction before, or where a hook runs.
bool entered(const Unit& u, uint32_t at) { return at == u.function.address || u.function.labels.count(at) || u.config.hooks.count(at); }

// Whether the instruction that uses the prefix set at `at` comes in the same straight piece of code: then it takes the value as a constant, and the register does not get it.
bool folded(const Unit& u, uint32_t at) {
    const uint32_t end = u.function.address + u.function.size;
    if (at != u.function.address && transfers(instruction_at(u, at - 4))) return false;
    const unsigned mine = which(instruction_at(u, at));
    for (at += 4; at < end && !entered(u, at); at += 4) {
        const Instruction i = instruction_at(u, at);
        if (transfers(i)) return false;
        const Role role = role_of(i);
        if (role == Role::uses || (role == Role::sets && which(i) == mine)) return true;                                       // or nobody ever sees it
        if (role == Role::shows) return false;
    }
    return false;
}

struct State {
    bool known[3] = {false, false, false};
    uint32_t value[3] = {ops::vfpu::kInOrder, ops::vfpu::kInOrder, 0};
    bool waiting = true;                                                                  // the control registers may hold a prefix, whether it is the one in force or not
};

// Before the instruction at `at`: back through the instructions that certainly ran before it, up to one that used the prefixes up.
State before(const Unit& u, uint32_t at) {
    State s;
    bool written = false;
    while (!entered(u, at)) {
        const Instruction i = instruction_at(u, at - 4);
        if (!transfers(i)) {
            if (at - 4 != u.function.address) {
                // In the slot of a jump. Control only comes here from it when that is a branch that was not taken, and then the slot has run, unless the branch is a likely one
                const Instruction jump = instruction_at(u, at - 8);
                if (transfers(jump) && (!jump.branch() || jump.always() || jump.likely() || jump.links())) return s;
            }
            const Role role = role_of(i);
            if (role == Role::shows) return s;
            if (role == Role::uses) {
                for (bool& k : s.known) k = true;                                         // what no vpfx* has set since then is as if there were none
                s.waiting = written;
                return s;
            }
            if (role == Role::sets) {
                if (!folded(u, at - 4)) written = true;
                if (const unsigned k = which(i); !s.known[k]) {
                    s.known[k] = true;
                    s.value[k] = value_of(i);
                }
            }
        }
        // A jump leaves the prefixes alone, and its slot runs before it goes anywhere
        at -= 4;
    }
    return s;
}

std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%Xu", unsigned(v));
    return text;
}

}  // namespace

std::string prefix(const Unit& u, const Instruction& i) {
    const State s = before(u, i.address);
    const bool none = s.value[0] == ops::vfpu::kInOrder && s.value[1] == ops::vfpu::kInOrder && s.value[2] == 0;
    const std::string values = hex(s.value[0]) + ", " + hex(s.value[1]) + ", " + hex(s.value[2]);
    if (!s.waiting) return none ? "" : ", ops::vfpu::Prefix{" + values + "}";
    const unsigned known = (s.known[0] ? 1 : 0) | (s.known[1] ? 2 : 0) | (s.known[2] ? 4 : 0);
    return known ? ", ops::vfpu::take_prefix(ctx, " + std::to_string(known) + ", " + values + ")" : ", ops::vfpu::take_prefix(ctx)";
}

bool emit_prefix(Unit& u, const Instruction& i) {
    if (role_of(i) != Role::sets) return false;
    if (!folded(u, i.address)) u.line("ctx.vfpu_control[%u] = %s;", which(i), hex(value_of(i)).c_str());
    return true;
}

void forget_prefixes(Unit& u, const Instruction& i) { if (before(u, i.address).waiting) u.line("ops::vfpu::forget_prefix(ctx);"); }

}  // namespace nue::legacy::mips::recomp::vfpu
