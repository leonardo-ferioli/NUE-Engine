// The assembler of the tests, and the list of functions that it makes.
#pragma once
#include "a32/random/program.hpp"
#include "a32_asm.hpp"

namespace random_guest {

class Builder : public arm_test::A32Asm {
public:
    Builder() : A32Asm(kCode) {}
    // A function begins here. A register is a bit: 1u << 13 for the stack pointer.
    Tested& begin(const std::string& kind, const std::string& text, bool thumb = false, uint32_t bases = 0, uint32_t small = 0) {
        align(4);
        functions.push_back({});
        Tested& f = functions.back();
        f.key = here() | uint32_t(thumb);
        f.kind = kind;
        f.text = text;
        f.bases = uint16_t(bases);
        f.small = uint16_t(small);
        return f;
    }
    std::vector<Tested> functions;
};

}  // namespace random_guest
