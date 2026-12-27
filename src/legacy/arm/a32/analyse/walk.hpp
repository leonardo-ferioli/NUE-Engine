// One function: from its entry to all that it reaches without leaving. The registers are followed as values along every way, where ways meet they are joined, and a block
// is walked again when more ways lead to it than before; so what is said about a jump is true for every way that leads there.
#pragma once
#include "a32/analyse/tables.hpp"

#include <unordered_set>

namespace nue::legacy::arm::tool::a32 {

// What is known about the rest of the program while one function is walked.
struct Known {
    std::unordered_set<uint32_t> entries;                               // keys at which functions begin
    std::map<uint32_t, uint32_t> sizes;                                 // by key, when somebody who knows said it
    std::map<uint32_t, uint32_t> middles;                               // keys inside a function where another one jumps to: the function they belong to
    std::map<uint32_t, std::set<uint32_t>> ways_in;                     // by function: keys in its middle where the guest arrives. They are landings
    std::unordered_set<uint32_t> no_return;                             // functions that nobody comes back from
    std::unordered_set<uint32_t> in_frames;                             // Thumb code that only ever leaves with the frame of its caller: a `bl` there is a far branch
    std::map<uint32_t, uint32_t> data;                                  // declared by the loader or by the options: address, end
    bool is_data(uint32_t address, uint32_t bytes) const;
    void add_data(uint32_t address, uint32_t bytes);
    uint32_t sized_owner(uint32_t key) const;                           // the function whose size has the key inside it, kUnknown when none does
};

struct Trouble {
    enum Kind : uint8_t {
        NoInstruction,  // the word is none of this processor
        Outside,        // the way leads out of the code of the program
        Data,           // into what the loader or the options call data
        OwnData,        // into a literal or a table of the function itself
        Length,         // a table without a bound: `text` has the lines for the options
        Computed,       // a jump that was not understood at all: the same
    };
    Kind kind;
    uint32_t pc, from;                                                  // where, and the instruction before it on the way
    std::string text;
    bool evidence() const { return kind < Length; }                     // against its being code at all
};

struct Walked {
    CodeFunction function;
    std::set<uint32_t> calls, tails;                                    // keys that code of this function calls, and goes to, outside it
    std::set<uint32_t> maybe;                                           // from tables of addresses that nothing counts, and addresses made from pc that it stored
    std::set<uint32_t> ends;                                            // addresses of instructions behind which the guest does not go on, although they could fall through
    std::set<uint32_t> literals;                                        // the words that it loads from beside its code
    std::set<uint32_t> tables;                                          // the addresses of words that are entries of its switches
    std::set<uint32_t> unknown;                                         // jumps to where only the running guest knows
    std::vector<Trouble> troubles;
    bool exits = false;                                                 // it returns, or leaves for a place that is not known
    bool by_link = false;                                               // some way out uses, or may use, the return address that it was called with
    bool by_frame = false;                                              // some way out takes its address from above its own frame
    bool saves_link = false, saves_stack = false;                       // stores them outside its frame: setjmp, or a switch of threads
    bool away = false;                                                  // some way out goes where memory says, with a stack pointer from there: longjmp, the same switch

    void next(const Instr& i, std::vector<uint32_t>& out) const;        // the instructions of the function that can come after it
};

class Walker {
public:
    Walker(const Options& options, Machine& machine, const Known& known, uint32_t key);
    Walked run();

private:
    struct Row {                                                        // an instruction and what came out of it when it was last looked at
        Instr i;
        std::optional<Site> site;
        std::vector<uint32_t> next;                                     // addresses in this function
        std::vector<uint32_t> calls, tails, maybe, landings, stored;
        Reads data;                                                     // literals and tables
        std::vector<Trouble> troubles;
        std::optional<uint32_t> literal;
        bool ends = false, table = false, exits = false, unknown = false, by_link = false, by_frame = false, saves_link = false, saves_stack = false, away = false;
    };

    // ---- walk.cpp
    void once();
    void block(uint32_t leader);
    void flow(uint32_t pc, const State& s);                             // the guest can be at `pc` like this
    bool go(Row& row, uint32_t key, const State& s);                    // from `row` to a key: inside, or out. False: it is outside
    bool outside(uint32_t pc) const;
    bool sound(Row& row, uint32_t pc);                                  // can code be there? A trouble of `row` when it cannot
    void queue(uint32_t leader) { work_.insert(leader); }
    std::set<uint32_t> reached() const;
    bool look_again();                                                  // something was learnt that changes the walk
    bool runs_out(uint32_t pc) const;                                   // straight code from here to a way out
    Walked collect();

    // ---- ways.cpp: each returns whether the guest goes on behind the instruction, with `s` as it is then
    bool branch(Row& row, State& s, bool maybe);
    bool call(Row& row, State& s, bool maybe);
    bool leave(Row& row, State& s, bool maybe);
    bool come_back(Row& row, State& s, State after, bool maybe, uint32_t back, uint32_t target);
    bool jump_table(Row& row, const State& after, bool maybe, const Table& table);
    bool of_functions(const Instr& i, const Table& table) const;
    std::optional<uint32_t> link_of(const State& s, const Instr& i) const;      // a return address that the function itself has put into lr
    bool given(Row& row, const State& after, bool maybe, bool& on);     // options.switches
    void take_effects(Row& row);
    void name_either(std::vector<uint32_t>& keys, const Instr& i, Value to) const;      // the addresses that a condition chose from
    std::string lines(const Instr& i, const std::vector<uint32_t>& targets) const;

    // ---- helpers.cpp
    std::optional<Table> table_behind(uint32_t callee, const State& s, uint32_t back);

    const Options& options_;
    Machine& m_;
    const Image& image_;
    const Known& known_;
    const Isa isa_;
    const uint32_t key_, start_, thumb_;
    uint32_t size_ = 0;                                                 // 0: not known

    struct Leader { State in; uint32_t joins = 0; };
    std::map<uint32_t, Leader> in_;                                     // by the address where a block begins
    std::map<uint32_t, uint32_t> block_;                                // instructions, and the leader whose block they were last walked in
    std::set<uint32_t> work_;                                           // lowest first: in most functions a block then comes after those that lead to it
    std::map<uint32_t, Row> rows_;
    std::set<uint32_t> called_;                                         // what this function calls is not a part of it, however else it goes there
    std::set<uint32_t> silent_;                                         // calls that nobody comes back from, because data lies behind them
    std::set<uint32_t> labels_;                                         // addresses of its own code that it stored for somebody
};

}  // namespace nue::legacy::arm::tool::a32
