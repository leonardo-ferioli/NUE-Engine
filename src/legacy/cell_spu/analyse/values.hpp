// What the first word of a register is known to be, as far as it takes to read a switch: a number, an address plus an index, an entry of a table.
//
// This is a guess at the program's intent and may be wrong: memory is taken as the file has it, and a call is taken to keep the registers from $80 on. So nothing is translated by
// it alone. The generated code compares the register with the places that were found and has a way out for every other one.
#pragma once
#include "analyse/flow.hpp"

#include <array>
#include <functional>
#include <unordered_map>

namespace nue::legacy::cell_spu::tool {

struct Value {
    enum Kind : uint8_t {
        Unknown,
        Number,                 // `number`
        Quad,                   // the quadword of the local store that holds the address `number`, turned so that the word there comes first
        Near,                   // `number` plus something unknown
        Row,                    // a quadword loaded from Near(number): which one is unknown
        Entry,                  // a word of the table at `number`, plus `base`. The next one is `step` bytes behind it
    };
    Kind kind = Unknown;
    uint8_t step = 0;
    uint32_t number = 0, base = 0;
    bool operator==(const Value&) const = default;
};
using Values = std::array<Value, 128>;

// `v` as a number: also when it is a word of the file.
std::optional<uint32_t> number_of(const Unit& unit, const Value& v);
// What an instruction makes of them. Calls are done by Flows, not here.
void step(const Unit& unit, uint32_t address, const isa::Insn& insn, Values& values);

// All of the code at once, joined where ways meet, until nothing changes.
class Flows {
public:
    Flows(const Unit& unit, const std::set<uint32_t>& starts);
    // Every instruction of the code in turn, with the values before it.
    void each(const std::function<void(uint32_t address, const isa::Insn& insn, const Values& before)>& visit) const;

private:
    void join(uint32_t block, const Values& values, std::vector<uint32_t>& open);
    template <class Visit> Values run(uint32_t block, Visit visit) const;           // through one block; the values behind it
    template <class Take> void leave(uint32_t last, const Values& after, Take take) const;

    const Unit& u_;
    Words begins_;                                                                  // blocks
    std::unordered_map<uint32_t, Values> known_;                                    // at the beginning of each block that something leads to
};

}  // namespace nue::legacy::cell_spu::tool
