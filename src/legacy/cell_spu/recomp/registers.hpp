// Which registers a function has to take from the context and to give back, and where.
//
// A function works on locals: the host's compiler puts them into registers and drops what nobody reads. At every place where control may leave, the context has to be right, so what
// was written since the last such place goes back first. `dirty` says which these are, `live` which locals are still needed, and what is given back counts as needed: so a register
// is loaded at the entry when some way leads from there to a use, or to a place that gives it back without having written it.
#pragma once
#include "recomp/ways.hpp"

namespace nue::legacy::cell_spu::tool {

using Registers = std::bitset<128>;
Registers reads(const isa::Insn& insn);             // by the C++ of the instruction: hints read nothing
Registers writes(const isa::Insn& insn);
// The host is asked, and the function goes on in the same breath when nothing speaks against it.
bool asks_host(const isa::Insn& insn);              // rdch, wrch

class RegisterUse {
public:
    RegisterUse(const Unit& unit, const Function& function);
    // Before instruction `n` of the function's code.
    const Registers& dirty(size_t n) const { return dirty_[n]; }
    const Registers& live(size_t n) const { return live_[n]; }
    // Behind it: what has to go back when the way on leaves the function, and what is needed on every way inside of it.
    const Registers& dirty_after(size_t n) const { return dirty_after_[n]; }
    const Registers& live_after(size_t n) const { return live_after_[n]; }
    const Registers& all() const { return all_; }   // that the function touches
    size_t index(uint32_t address) const;           // of an instruction of the function

private:
    template <class Take> void each_inside(size_t n, Take take) const;          // the instructions of this function that instruction n leads to without leaving it
    void work_out_dirty();
    void work_out_live();
    Registers needed(size_t n, const isa::Insn& insn) const;

    const Unit& u_;
    const Function& f_;
    std::vector<Registers> dirty_, live_, dirty_after_, live_after_;
    Registers all_;
};

}  // namespace nue::legacy::cell_spu::tool
