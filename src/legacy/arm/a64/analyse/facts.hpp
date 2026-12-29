// What registers hold at the beginning of every block of a function, whichever way led there: a compiler takes the address of a table out of a loop, or copies an index long
// before the jump that uses it.
#pragma once
#include "a64/analyse/graph.hpp"
#include "a64/analyse/solve.hpp"

#include <optional>

namespace nue::legacy::arm::tool::a64::find {

// Of x0 to x30. Null: nothing. A value is a constant, an expression over named values, one of a few constants (OneOf), or `narrow`: some number below 2^32.
struct Known {
    std::array<Value, 31> of{};
    bool operator==(const Known&) const = default;
};
class Facts {
public:
    // Jumps in `open` may go to every block. {}: the function did not settle.
    Facts(const Module& module, const Graph& graph, Pool& pool, Budget& budget, const std::vector<Pad>& pads, const std::set<uint32_t>& open);
    bool settled() const { return settled_; }
    void enter(uint32_t block, State& state) const;                     // puts what is known there into the registers
    static void enter(const Known& known, Pool& pool, State& state);
private:
    Pool& pool_;
    std::vector<std::optional<Known>> in_;
    bool settled_ = false;
};

}  // namespace nue::legacy::arm::tool::a64::find
