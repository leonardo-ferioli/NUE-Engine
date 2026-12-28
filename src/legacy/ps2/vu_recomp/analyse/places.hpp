// Where a program can be, whatever its pipelines are like: every place with those that can follow it, and how soon after each one something is read (Ahead).
//
// A place is an instruction together with the one after it. That is the next one in memory, or, in the slot of a branch, the one where the branch goes: a branch is taken or not when it is executed, and its slot is
// another place for each way it can go on. A branch in the slot of a branch then needs nothing of its own.
#pragma once

#include "nue_legacy/ps2/vu_recomp/pipeline.hpp"
#include "nue_legacy/ps2/vu_recomp/programs.hpp"

#include <map>
#include <set>
#include <tuple>
#include <vector>

namespace nue::legacy::ps2::vu_recomp {

// The code memory, as much of it as a program brought
class Code {
public:
    explicit Code(const ProgramCode& program);
    unsigned unit() const { return unit_; }
    uint32_t bytes() const { return kCodeBytes[unit_]; }
    uint32_t mask() const { return bytes() - 1; }
    bool known(uint32_t at) const { return at >= begin_ && at + 8 <= end_; }
    const Instruction& at(uint32_t at) const { return pairs_[(at - begin_) / 8]; }                             // of a known place
    std::span<const uint8_t> range(uint32_t begin, uint32_t bytes) const { return {bytes_.data() + (begin - begin_), bytes}; }
private:
    unsigned unit_;
    uint32_t begin_, end_;
    std::vector<uint8_t> bytes_;
    std::vector<Instruction> pairs_;
};

struct Place {
    uint32_t at = 0, after = 0;
    bool last = false;                                           // the program ends with this pair
    friend bool operator<(const Place& a, const Place& b) { return std::tie(a.at, a.after, a.last) < std::tie(b.at, b.after, b.last); }
};

// How one place follows another
struct Follower {
    enum Kind : uint8_t { always, taken, not_taken, landing };   // landing: a jump through a register, and the register says so
    Kind kind = always;
    unsigned place = 0;
};
struct PlaceNode {
    Place place;
    bool known = false;                                          // the code is there
    bool open = false;                                           // a jump through a register, which may also go somewhere else
    std::vector<Follower> next;
    Ahead ahead;                                                 // counted from the pair before this one, which has just begun: 1 is this one
};

class Places {
public:
    Places(const Code& code, uint32_t start, const std::vector<uint32_t>& targets);

    const std::vector<PlaceNode>& nodes() const { return nodes_; }                                              // the first one is the start
    std::vector<uint32_t> ends() const;                          // where MSCNT goes on
    bool open() const;                                           // some jump can go where nobody knows

private:
    using Marks = std::set<std::pair<unsigned, uint32_t>>;       // an integer register, and a byte address that it was given
    unsigned place(const Place& p);
    void follow(uint32_t start);
    std::vector<uint32_t> landings(const Instruction& i) const;
    void look_ahead();

    const Code& code_;
    std::vector<uint32_t> targets_;
    Marks links_, constants_;                                    // of BAL and JALR; of IADDIU and the like with vi0
    std::vector<PlaceNode> nodes_;
    std::map<Place, unsigned> index_;
};

}  // namespace nue::legacy::ps2::vu_recomp
