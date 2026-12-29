// The registers of a fragment program. r0 to r47 hold four floats of 32 bits, h0 to h63 four of 16, and they are the same storage: h0 lies in r0.xy, h1 in r0.zw, h2 in
// r1.xy. Most programs use a register in one way only, and then it is a plain variable; one that is used in both, or holds packed bits, is four words.
#pragma once
#include "shaders/emit/writer.hpp"
#include "shaders/isa/fragment.hpp"

#include <array>
#include <vector>

namespace nue::legacy::ps3::rsx::shaders::fragment {

class Registers {
public:
    explicit Registers(Writer& writer) : w_(writer) {}
    // Before the first use: every register that the program names, and those that are handed out at its end.
    void plan(const std::vector<Instruction>& program);
    void uses(uint32_t n, bool half);

    Id read(uint32_t n, bool half);                                                  // four floats
    Id read_bits(uint32_t n);                                                        // four words of r<n>
    // Those components of the mask whose `pass` (four bools; 0: all) is true. A value for a half register is one that such a register can hold.
    void write(uint32_t n, bool half, Id value, uint32_t mask, Id pass);
    void write_bits(uint32_t n, Id value, uint32_t mask, Id pass);
    void write_variable(Id variable, Id type, Id value, uint32_t mask, Id pass);      // the same for a register of another kind

private:
    enum Use : uint8_t { Full = 1, Half = 2, Bits = 4 };
    bool as_words(uint32_t n) const { return (use_[n] & Bits) || use_[n] == (Full | Half); }
    Id variable(uint32_t n, uint32_t which);                                         // which: 0 the whole register, 1 and 2 its halves

    Writer& w_;
    std::array<uint8_t, 64> use_{};
    std::array<std::array<Id, 3>, 64> variables_{};
};

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
