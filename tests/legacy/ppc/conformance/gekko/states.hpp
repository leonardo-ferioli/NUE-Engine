// The registers and the memory an instruction is tried with: at random, with many numbers from the edges, and with an address that lies in the window of memory.
#pragma once
#include "conformance/gekko/state.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::ppc::test {

class States {
public:
    // doubles_in_singles: single-precision instructions also get operands that no single holds, about which only exact_single promises something
    explicit States(bool doubles_in_singles) : doubles_in_singles_(doubles_in_singles) {}
    // Fills everything. Returns the address the instruction reaches, or 0.
    uint32_t make(const tool::Insn& i, State& s, uint8_t (&memory)[kMemoryBytes]);

private:
    uint32_t next() { state_ ^= state_ << 13; state_ ^= state_ >> 7; state_ ^= state_ << 17; return uint32_t(state_ >> 16); }
    uint32_t below(uint32_t n) { return (next() >> 4) % n; }
    uint32_t integer();
    uint32_t single();                                                  // the bits of one
    uint64_t single_as_double();
    uint64_t number();                                                  // any double
    void floating(const tool::Insn& i, State& s);
    uint32_t address(const tool::Insn& i, State& s);

    uint64_t state_ = 0x9E3779B97F4A7C15ull;
    bool doubles_in_singles_;
};

}  // namespace nue::legacy::ppc::test
