// Where an instruction leads. The analysis, the check for problems and the translation ask the same questions here.
#pragma once
#include "recomp/unit.hpp"

namespace nue::legacy::cell_spu::tool {

enum class Flow : uint8_t {
    Next,               // to the next instruction, also when the host is asked in between
    Jump,               // br, bra
    Branch,             // brz and its like: to the target or on
    Call,               // brsl, brasl
    ReadPlace,          // brsl $n, .+4: the program wants to know where it is. No call
    Stay,               // a branch to itself, with or without a link: the program waits for good
    Register,           // bi
    RegisterBranch,     // biz and its like
    RegisterCall,       // bisl
    EventCall,          // bisled: a call through a register when an event waits
    Return,             // iret
    Stop,               // stop, stopd: on when the host lets it
    Illegal,
};
Flow flow(const Unit& unit, const isa::Insn& insn, uint32_t address);

inline bool has_target(Flow f) { return f == Flow::Jump || f == Flow::Branch || f == Flow::Call; }              // in the instruction: isa::target()
inline bool through_register(Flow f) { return f == Flow::Register || f == Flow::RegisterBranch || f == Flow::RegisterCall || f == Flow::EventCall; }
inline bool is_call(Flow f) { return f == Flow::Call || f == Flow::RegisterCall || f == Flow::EventCall; }
// The target is somebody else's code: the configuration says so, or a program that lies anywhere names an address of the local store itself.
bool leads_away(const Unit& unit, const isa::Insn& insn, uint32_t address);
// A channel that this instruction cannot use: 14 is only written, 13 and 15 are only read. The SPU answers it as it answers a word that is no instruction.
bool wrong_channel(const isa::Insn& insn);

// The places inside of the function that an instruction leads to: not those of a call, and not what other code brings. Places without code are among them.
template <class Take> void each_way(const Unit& u, uint32_t address, const isa::Insn& n, Take take) {
    const Flow f = flow(u, n, address);
    if ((f == Flow::Jump || f == Flow::Branch) && !leads_away(u, n, address)) take(isa::target(n, address));
    if (f == Flow::Register || f == Flow::RegisterBranch) if (const auto t = u.targets.find(address); t != u.targets.end()) for (const uint32_t to : t->second) take(to);
    const bool on = f == Flow::Next || f == Flow::Branch || f == Flow::ReadPlace || f == Flow::RegisterBranch || f == Flow::EventCall || ((f == Flow::Call || f == Flow::RegisterCall || f == Flow::Stop) && u.goes_on[address / 4]);
    if (on) take(next(address));
}

}  // namespace nue::legacy::cell_spu::tool
