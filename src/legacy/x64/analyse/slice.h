// Values followed backwards through one function, for the jump tables: where a register was last written, which address it holds, how large it can be
// (program.h).
//
// The ways are those of the steps decoded so far, with the jump tables known so far. An answer holds on all of them, or there is none: a check that only one
// of two ways makes bounds nothing.
#pragma once
#include "program.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace nue::x64recomp {

// Where a value lives: a general register, or a word of memory named by a register and a displacement (a register that was put on the stack, a field of an
// object).
struct Place {
    enum Kind : uint8_t { Nowhere, Register, Memory };
    static constexpr uint8_t kImage = 16;        // Memory: not a register but the image, `displacement` is the RVA

    Kind kind = Nowhere;
    uint8_t number = 0;              // the register, 0 to 15 (rax rcx rdx rbx rsp rbp rsi rdi r8 to r15), or the one the address starts from
    uint16_t bits = 64;              // how much of it is meant, from its lowest bit
    int64_t displacement = 0;

    explicit operator bool() const { return kind != Nowhere; }
    bool same(const Place& o) const { return kind == o.kind && number == o.number && displacement == o.displacement; }
};

// Nowhere: an immediate, an address with an index, ah and its kin.
Place place_of(const Decoded& code, unsigned operand);
Place place_of(ZydisRegister general);

struct Bound {
    bool known = false;
    bool checked = false;            // the code makes sure of it. False: only the width of a byte says so
    uint64_t most = 0;               // the value is at most this
};

class Slice {
public:
    static constexpr size_t kNoStep = ~size_t(0);

    Slice(const Program& program, const Function& function);

    // A step is named by its index in Function::steps; "at" a step is just before it runs.
    Decoded code(size_t step) const { Decoded d; decode(program_.image, steps_[step].rva, d); return d; }
    // The one instruction that wrote `place` last on every way to `step`. kNoStep: there are several, or the value comes from outside the function.
    size_t writer_of(const Place& place, size_t step) const;
    // The same, past the instructions that only move the value: the one that made it. `place` becomes where that one put it.
    size_t maker_of(Place& place, size_t step) const;
    // `writer` writes `place`: where the same value was at `writer`, if it only moves or extends it. Nowhere: it makes a new one.
    Place copied_from(size_t writer, const Place& place) const;
    // The address in the image that `place` holds at `step`, as an RVA; kNone when nobody knows.
    uint64_t address(const Place& place, size_t step, unsigned depth = 0) const;
    // The number it holds, if the code puts one there.
    std::optional<uint64_t> number(const Place& place, size_t step, unsigned depth = 0) const;
    // How large it can be, from the checks and the masks on the ways to `step`.
    Bound bound(const Place& place, size_t step) const;

private:
    struct Edge { uint32_t from; bool jumped; };       // `jumped`: by the jump of `from`, not by running on
    struct Effects { uint16_t registers = 0; bool known = false, flags = false, memory = false, call = false; };

    size_t index_of(uint64_t rva) const;
    const Effects& effects(size_t step) const;
    bool writes(size_t step, const Place& place) const;
    bool writers(const Place& place, size_t step, std::vector<size_t>& out) const;
    bool unchanged(const Place& place, size_t since, size_t step) const;
    bool same_value(Place a, Place b, size_t step) const;
    uint64_t address_written(const Place& place, size_t writer, unsigned depth) const;
    // slice_bounds.cpp
    uint64_t widest(const Place& place, size_t step, unsigned bits, unsigned depth) const;
    std::optional<uint64_t> limit_of_result(size_t writer, const Place& place, unsigned depth = 0) const;
    std::optional<uint64_t> limit_where(size_t reader, bool holds, Place place) const;

    const Program& program_;
    const Function& function_;
    const std::vector<Step>& steps_;
    std::vector<uint32_t> first_;                      // the edges that lead to step i are edges_[first_[i]] to edges_[first_[i + 1] - 1]
    std::vector<Edge> edges_;
    mutable std::vector<Effects> effects_;
    mutable std::vector<uint32_t> visited_;            // the number of the search that saw a step last
    mutable uint32_t search_ = 0;
    mutable size_t work_ = 50000000;                   // steps that all searches together may look at: after that nothing is known any more
};

}  // namespace nue::x64recomp
