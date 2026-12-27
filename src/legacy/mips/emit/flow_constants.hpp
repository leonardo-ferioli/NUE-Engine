// What is known about the general registers while a block of code is written: the addresses that `lui` and the instruction after it make. It decides nothing but the form of a load or store (Unit::where), so
// whatever is not followed here only costs the test that the plain form makes. Everything is forgotten at a label and at a call.
#pragma once

#include "decode/instruction.hpp"

#include <array>

namespace nue::legacy::mips::recomp {

class Constants {
public:
    enum class Kind : uint8_t { unknown, number, section };      // section: an address in a section that can be loaded anywhere. Its number is not known, but it is memory
    struct Known { Kind kind = Kind::unknown; uint32_t value = 0; };

    Constants() { forget(); }
    void forget();
    const Known& of(unsigned reg) const { return known_[reg]; }
    // The instruction `i` has run. `moved`: a loader changes it, because it holds half of an address in a section that can be loaded anywhere.
    void after(const Instruction& i, bool moved);

private:
    std::array<Known, 32> known_;
};

}  // namespace nue::legacy::mips::recomp
