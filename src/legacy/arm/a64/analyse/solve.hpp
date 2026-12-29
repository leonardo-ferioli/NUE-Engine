// From a value and the conditions of the way that leads to it to the numbers that it can be: an index is bounded by a comparison, by a mask, by a minimum, and each index
// gives one target.
//
// Translated from valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT (licenses/totk-pc-recomp-MIT.txt).
#pragma once
#include "a64/analyse/state.hpp"

#include <functional>
#include <optional>
#include <set>

namespace nue::legacy::arm::tool::a64::find {

inline constexpr uint32_t kMostCases = 4096;                            // entries of a table

// Work that one function may cost: instructions followed, assignments tried. Beyond it nothing in the function counts as resolved.
struct Budget {
    struct Spent {};
    int64_t left = 1 << 22;
    void spend(int64_t n) { if ((left -= n) < 0) throw Spent{}; }
};

struct Read { uint64_t address = 0; uint32_t bytes = 0; };              // a table entry that was looked at
struct Places {
    std::set<uint64_t> at;                                              // addresses; the image is at kImage
    std::vector<Read> read;
    bool by_pointer = false;                                            // some came from memory that the guest can write: a loader puts them there, and others may be put later
};

class Solver {
public:
    Solver(const Memory& memory, const Pool& pool, Budget& budget) : memory_(memory), pool_(pool), budget_(budget) {}
    // Everything that `target` can be on this way, when that is certain. by_shape: also from what a mask or a byte can be at most.
    std::optional<Places> solve(Value target, const State& state, bool by_shape);
    // The entries of a table that nothing bounds, for as long as `sensible` agrees with where they lead. {} when there is no table at a known place.
    std::optional<Places> until(Value target, const std::set<uint64_t>& stops, const std::function<bool(uint64_t)>& sensible, uint32_t& bytes);
private:
    struct Choice { Value what; std::vector<uint64_t> values; };
    struct Flags { bool n, z, c, v; };
    std::optional<uint64_t> number(Value v);
    void assume(Value v, uint64_t n) { v->valued = now_; v->known = true; v->memo = n; }
    static Flags set_flags(Op op, uint32_t size, uint64_t x, uint64_t y);
    static bool holds(uint32_t condition, const Flags& f);
    void flags(Value f, std::vector<std::optional<Flags>>& out);        // those that are possible; an empty one: anything
    bool contradicted(const Condition& c);                              // for certain, by what is assumed now
    std::vector<Choice> bounds(const State& state);
    bool never_negative(Value v, uint32_t size, const State& state);
    std::optional<std::vector<uint64_t>> shape(Value v, uint32_t depth = 0);

    const Memory& memory_;
    const Pool& pool_;
    Budget& budget_;
    uint32_t now_ = 0;
    std::vector<Read> read_;
    bool by_pointer_ = false;
    bool any_byte_ = true;                                              // shape(): a byte that was loaded or cut out is a bound too
};

}  // namespace nue::legacy::arm::tool::a64::find
