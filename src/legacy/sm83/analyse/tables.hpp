// Tables of addresses, and rows of jumps. Where a table begins is known from the value that a jump goes to (constants.hpp); how long it is stands nowhere, so it is read entry by entry, and what an entry leads to is
// followed before the next one is read: the code that comes behind a table is most often one of its targets.
//
// After gbkit's recomp/tables.py (vs-sr-dev/gbkit 1bdfdc9360686213c518d33cb2e21ee1269875e3, Copyright (c) 2026 Samuele Voltan) and the rules of retrorecomp's read_table and jp_run (Xalcker/retrorecomp 83259f0,
// gb/src/gbrecomp/gbrecomp.c, Copyright (c) 2026 Xalcker); both MIT, texts in licenses/.
#pragma once

#include "analyse/constants.hpp"
#include "analyse/graph.hpp"

#include <map>
#include <vector>

namespace nue::legacy::sm83::recomp {

class Walk;

struct Shape {
    Location where;                                // of the lowest byte of the first entry
    unsigned stride = 2;                           // bytes from one entry to the next
    unsigned low = 0, high = 1;                    // where the halves of the address are, from there. Two tables, one with the lower halves and one with the upper: high is then the distance between them
    int bank = -1;                                 // where the bank is that goes with it, or -1
    std::vector<uint16_t> banks;                   // the ones that are at 4000 when it jumps, for entries that name none
    bool counted = true;                           // the index was multiplied where that could be seen. If not, a pointer that is moved along looks the same, and the table has to be where some instruction points
    bool behind = false;                           // right behind the CALL: an address that some instruction loads does not end it
    unsigned least = 1;                            // fewer entries than this are no table
};

class Tables {
public:
    Tables(const RomView& rom, Graph& graph, unsigned longest = 256) : rom_(rom), graph_(graph), longest_(longest) {}

    // What a jump to (high, low) says about a table, when both halves were read with the same index. `bank`: what the mapper was given last. Several, when several banks can be at 4000.
    std::vector<Shape> shapes(const Value& high, const Value& low, const Value& bank, const State& x, const Location& jump) const;
    // One that the configuration names. It is read by whoever knows the file; here it is only known to be there.
    void given(const Table& table);
    // False when its first entries are none. Known ones get one more origin.
    bool add(Walk& walk, const Shape& shape, const Origin& origin);
    // Reads one more entry of one table. False when all of them have come to their end.
    bool read(Walk& walk);

    // Certain code begins inside of a table: it was shorter.
    void end_before(const Location& code);
    // After Graph::sweep: tables that nobody jumps through any more, and entries whose code turned out to be none.
    void sweep(Walk& walk);

    // `jump` is a JP n16: three or more side by side are a table that is jumped into.
    void row(Walk& walk, const Location& jump);
    // The banks that begin with such a row, in as far as `address` is one of its jumps: a call there, with a bank that nobody knows, goes to any of them.
    std::vector<uint16_t> interfaces(uint16_t address);

    std::vector<TableFound> found() const;

private:
    struct Entry { std::vector<Location> to; };
    struct Known { Shape shape; std::vector<Origin> origins; std::vector<Entry> entries; bool done = false, given = false; unsigned count = 0; int target_bank = -1; };        // count, target_bank: of a given one

    bool acceptable(const Walk& walk, const Shape& shape, unsigned n, std::vector<Location>* to) const;
    bool entry(Walk& walk, Known& t);
    void hold(const Known& t, unsigned n, Held what);
    void cut(Known& t, unsigned n);                 // entry n and what is behind it are none
    bool is_jump(unsigned window, uint16_t bank, int address) const;

    const RomView& rom_;
    Graph& graph_;
    unsigned longest_;
    std::map<Location, Known> tables_;
    std::map<uint16_t, unsigned> rows_;            // by bank: jumps in the row at 4000
};

// Whether somebody could mean code by this address: ROM, and neither the header nor the first bytes of all, which stand for nothing.
inline bool sensible(unsigned address) { return address >= 0x0008 && address < 0x8000 && !(address >= 0x0104 && address < 0x0150); }

}  // namespace nue::legacy::sm83::recomp
