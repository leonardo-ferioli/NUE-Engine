// The instructions that were found and how control goes from one to the next: enough to take back what a wrong guess led to, and nothing else with it.
#pragma once

#include "analyse/analysis.hpp"
#include "analyse/rom_view.hpp"

#include <compare>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace nue::legacy::sm83::recomp {

// How certain it is that control goes that way: the instruction says so; a routine that is called comes back; or a table, a value or a name says so.
enum class Strength : uint8_t { sure, assumed, guess };

// What is certain about an instruction. given: 0100, the configuration or a trace, and what follows from them for sure. firm: from there also behind calls, and from the interrupts. weak: a guess was needed.
enum class Level : int8_t { unreached = -1, weak, firm, given };

struct Edge {
    Location to;
    Found how = Found::jump;
    Strength strength = Strength::sure;
    bool next = false;                             // the line goes on there: no arrival from somewhere else
};

struct Node {
    isa::Instruction instruction;
    bool decoded = false;                          // false: control goes there, and nobody has looked yet
    Level level = Level::unreached;
    Location head;                                 // the place where the line begins that it was decoded in (walk.hpp)
    std::vector<Edge> out;
    std::vector<Location> in;
    bool points = false;                           // it loads the address of something in the ROM into a pair of registers
    Location constant;
    Location arguments;                            // bytes behind a CALL that belong to it
    unsigned argument_bytes = 0;
};

struct Root { Location where; Found how; Level level; };

// What bytes are that are no instructions.
enum class Held : uint8_t { nothing, given, table, arguments };

// Something that was learned about the jump at `jump` when control passed `site`, a call or the jump itself. The edges that follow from it begin at the site.
struct Origin {
    Location site, jump;
    friend auto operator<=>(const Origin&, const Origin&) = default;
};

class Graph {
public:
    explicit Graph(const RomView& rom);
    const std::map<Location, Node>& nodes() const { return nodes_; }
    Node* find(const Location& where);
    const Node* find(const Location& where) const;
    bool decoded(const Location& where) const { const Node* n = find(where); return n && n->decoded; }

    void root(const Location& where, Found how, Level level);
    const std::vector<Root>& roots() const { return roots_; }
    // False when this way was found to be wrong before.
    bool link(const Location& from, const Edge& edge);
    void unlink(const Location& from, const Location& to);
    void decode(const Location& where, const isa::Instruction& i, const Location& head);
    void points_to(const Location& where, const Location& constant);
    void set_arguments(const Location& call, const Location& where, unsigned bytes);
    // A line begins here from now on. Returns the beginning of the line that this was a part of.
    Location take_over(const Location& where);

    // What control must not reach: a missing opcode is there, or this leads to one. True only as long as nothing certain goes there.
    bool refuses(const Location& where);
    // There is no instruction at `bad`. Goes back to the last choice that led there and takes it away with everything that has no other way out: behind a call, a guess, one side of a condition in code that is certain.
    void reject(const Location& bad);
    // Control ends here because somebody said so ([[data]]).
    void drop(const Location& where);
    // Takes away what no root reaches any more, and works out the levels again. False when there was nothing to do.
    bool sweep();
    // The places that went away since the last call.
    std::vector<Location> take_erased() { return std::exchange(erased_, {}); }
    // Instructions that go on into something that is none, and that were not taken away for it.
    const std::set<Location>& ran_into() const { return ran_into_; }

    Held held(const Location& where) const { return held_[where.window][where.offset()]; }
    void hold(const Location& where, unsigned bytes, Held what);
    bool covered(const Location& where) const { return covers_[where.window][where.offset()] != 0; }          // the byte belongs to an instruction
    bool points_at(const Location& where) const { return constants_.count(where) != 0; }                     // some instruction loads this address

private:
    void raise(const Location& where, Level level);
    void cut(const Location& from, const Location& to);
    void erase(const Location& where);
    void cover(const Location& where, unsigned bytes, int by);

    std::map<Location, Node> nodes_;
    std::vector<Root> roots_;
    std::set<std::pair<Location, Location>> cut_;
    std::set<Location> refused_, ran_into_;
    std::vector<Location> erased_;
    std::vector<uint8_t> covers_[2];               // by window and place in the file: how many instructions have the byte
    std::vector<Held> held_[2];
    std::map<Location, unsigned> constants_;
    bool changed_ = false;
};

}  // namespace nue::legacy::sm83::recomp
