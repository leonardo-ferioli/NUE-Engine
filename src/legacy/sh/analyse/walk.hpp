// One function, followed from its first instruction: both sides of a conditional branch, the slot of every delayed instruction, what comes after a call. A walk stops at `rts`, `rte`, a jump that nobody understands,
// the beginning of another function (a tail call), data, and a word that is no instruction.
//
// "Somebody's slot" and "a start" are two facts. An instruction can be the slot of one jump and the target of another; then it is in both sets, and the walk goes on behind it from the start.
//
//   Walk walk;  walk.section = 0;  walk.address = 0x8C010000;
//   follow_function(map, surroundings, walk);           follows, finds out what registers hold, resolves jumps through them, and follows again until there is nothing new (walk_build.cpp)
#pragma once

#include "analyse/analysis_map.hpp"

#include <functional>

namespace nue::legacy::sh::recomp::discovery {

// How the program gets to an address that a straight line of code begins at.
enum Reached : uint8_t { kEntered = 1, kJumped = 2, kReturned = 4 };          // the function's own address; by a jump inside the function; from a call

struct Literal { uint8_t bytes = 0; bool constant = false; };                  // constant: its address is known when the code is translated. In a slot of the SH-2 it depends on where the jump goes

struct FoundTable {                          // a jump through a register that can go to several places
    uint32_t table = 0, view = 0;            // as in JumpTable; 0 for several tables
    bool open = false;
    std::vector<uint32_t> targets;           // addresses in the section, each once, in the order they first appear
    std::vector<ProgramRange> reads;         // the entries
    std::vector<ProgramRange> spans;         // all of it, with what lies between the entries. Several when several computations end at one `jmp`
    bool covers(uint32_t a) const { for (const ProgramRange& r : spans) if (a - r.address < r.size) return true; return false; }
};

// Registers that a function keeps for its caller (r8 to r14), as far as their value is known.
struct Kept {
    uint8_t known = 0;                       // bit 0: r8
    std::array<uint32_t, 7> value{};
    bool operator==(const Kept&) const = default;
};
void meet_kept(Kept& into, const Kept& other);                                 // what both know

struct Learned {                             // what the values of registers said about the whole of a function (constants.hpp)
    std::vector<ProgramRange> stores;        // to an address that is known
    std::set<uint32_t> pointers;             // literals of 32 bits, and numbers that are known and go to memory: each might be the address of a function
    std::set<uint32_t> computed;             // sums of two known numbers: code that does not depend on where it is loaded makes its pointers like this
    std::set<uint32_t> dereferenced;         // addresses that something is loaded from or stored to: data, whatever it looks like
    std::set<uint32_t> landings;             // code addresses that the program puts in PR or SPC by itself: somebody will return there
    std::set<uint32_t> vbr;                  // values that VBR gets
    std::map<uint32_t, uint32_t> looks;      // loads whose address is known: by the address of the instruction
    std::map<uint32_t, Kept> exits;          // by the address of the function that this one goes on in
    bool inner = false;
};

struct Walk {
    uint32_t section = 0, address = 0;
    uint32_t size = 0;                       // when somebody said it. Then what lies inside is looked at even if the jump that leads there is not understood
    bool guess = false;                      // a guess is dropped at the first thing that looks wrong
    Kept kept;                               // on entry

    std::set<uint32_t> starts, slots;
    std::map<uint32_t, uint8_t> reached;     // Reached, by the address of a line's first instruction. Also for addresses that turned out not to be code
    std::map<uint32_t, Literal> literals;
    std::set<uint32_t> indirect;             // jumps and calls through a register
    std::set<uint32_t> unresolved;           // those that nobody understands
    std::map<uint32_t, uint32_t> targets;    // those with one known value (GuestFunction::targets)
    std::map<uint32_t, FoundTable> tables;   // `jmp` and `braf`
    std::map<uint32_t, FoundTable> handlers; // `jsr` and `bsrf` through a table: calls, one of its targets each time
    std::set<uint32_t> calls;                // where they go, as the program has the address
    std::set<uint32_t> tails;                // the same for jumps to other functions
    std::set<uint32_t> nowhere;
    struct Bad { uint32_t at = 0; const char* why = ""; };
    std::vector<Bad> bad;                    // what stopped it that should not have
    Learned learned;

    // Decisions that outlive starting again: calls that do not come back (the address behind them), and code that is a literal as well.
    std::set<uint32_t> cut, both;
};

// Follows lines of code in one section. Knows nothing of registers: those jumps are left in Walk::indirect.
class Walker {
public:
    Walker(const SectionMap& map, const std::function<bool(uint32_t)>& is_function, Walk& walk) : map_(map), is_function_(is_function), walk_(walk) {}

    void begin_again();                                          // forgets everything but the decisions
    void reach(uint32_t address, uint8_t how);                   // a line begins there
    bool follow();                                               // until nothing is left to follow; true when there are new instructions, or new places where lines meet
    // After everything was followed: looks at what stopped the walk, and says in Walk::bad what should not have. True: something was decided, and the walk has to begin again.
    bool mend();

private:
    struct Dead { uint32_t at, to; const char* why; bool own; };         // stopped at `at`; `to`: where there is no code. The same but for a jump that leads out of the section
    void line(uint32_t a);
    void jump(uint32_t from, uint32_t to);
    void literal(const Instruction& i, uint32_t pc);
    bool own_data(uint32_t a) const;
    uint32_t behind_call(uint32_t a) const;

    const SectionMap& map_;
    const std::function<bool(uint32_t)>& is_function_;
    Walk& walk_;
    std::vector<uint32_t> work_;
    bool news_ = false;
    std::vector<Dead> dead_;
};

// The walk as blocks, and the addresses inside it that a block falls into the middle of another at.
std::vector<Block> blocks_of(const SectionMap& map, const Walk& walk, std::set<uint32_t>* fallen_into = nullptr);

// What a function has around it.
struct Surroundings {
    std::function<bool(uint32_t)> is_function;                   // another function begins at this address of the section
    const SectionConfig* config = nullptr;                       // jump tables that somebody wrote down win
    const std::map<uint32_t, FoundTable>* tables = nullptr;      // of this section, by the jump: found in another function that has the same code
};
void follow_function(const SectionMap& map, const Surroundings& around, Walk& walk);

}  // namespace nue::legacy::sh::recomp::discovery
