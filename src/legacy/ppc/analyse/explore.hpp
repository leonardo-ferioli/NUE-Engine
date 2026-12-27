// Following the code from every place where a function starts. Each instruction is followed once, whichever function comes to it first: where one function ends and
// the next begins is settled afterwards, by address (extents.cpp), so that it does not depend on the order.
//
// What a jump leads to is a question of its own, because a compiler ends a function with a jump to another one. A jump stays in the function when no other start lies
// between the two, and its target does not look like a start itself. A wrong answer costs speed and never sense: a function that is cut in two goes from one part to
// the other with a tail call.
#pragma once
#include "analyse/code.hpp"
#include "analyse/jumps.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

namespace nue::legacy::ppc::tool::analysis {

struct Start {
    uint32_t size = 0;                          // in bytes, when the loader or the configuration says it
    bool outside = false;                       // an import's stub, or a function that the port provides: its neighbours end there, and nobody translates it
    std::vector<uint32_t> roots;                // places that nothing leads to, and that belong to the function all the same
};

class Explorer {
public:
    explicit Explorer(Unit& unit);

    Unit& unit;
    Code code;
    std::map<uint32_t, Start> starts;
    std::map<uint32_t, JumpTable> tables;       // by the address of the bctr
    std::unordered_set<uint32_t> labels;        // of all of them
    std::map<uint32_t, uint32_t> places;        // where they lie in memory: address, bytes
    std::set<uint32_t> lost;                    // every bctr that jumps inside its function, to places nobody knows
    std::map<uint32_t, std::set<uint32_t>> entries;     // of functions that the configuration calls flat: places inside that something names
    std::unordered_set<uint32_t> restores;      // labels of the helpers that restore registers
    std::vector<uint32_t> made;                 // addresses of code that two instructions make: perhaps functions
    std::set<uint32_t> named;                   // code whose address the code makes, and that is placed as functions are
    std::vector<std::string> notes;             // for the report

    // A function starts here, unless it is no code, or lies in a flat function of the configuration: then it is an entry of that one.
    void add(uint32_t address, uint32_t size = 0);
    void add_outside(uint32_t address, uint32_t size = 0);
    void run();                                 // follows every start that waits, and what that finds

    uint32_t start_of(uint32_t address) const;  // the last start that is not above it; there has to be one
    uint32_t end_of(uint32_t start) const;      // where its code ends at the latest: at the next start, by its size, with the section
    uint32_t whole(uint32_t address) const;     // the flat function of the configuration that this lies in, start included. 0: none
    bool in_table(uint32_t address) const;      // a word of a jump table that was read

private:
    struct Body {                               // a function while it is followed
        uint32_t start = 0, size = 0;           // size 0: nobody has said it
        bool whole = false;                     // a flat function of the configuration: calls into it stay in it
        std::vector<uint32_t> stack;
        std::map<uint32_t, Jump> jumps;         // every bctr that was met, with what is known of it
        std::set<uint32_t> closed;              // of them, those that nobody asks about again: there is no answer that holds
        uint32_t high[32] = {}, highs = 0;      // what lis wrote, and a bit for each register that has such a number
    };
    Body body(uint32_t start) const;
    void follow(uint32_t start);
    void walk(Body& b, uint32_t from);
    void walk(Body& b);                         // from every place on its stack
    void root(Body& b, uint32_t at);            // code of this function that nothing leads to
    bool step(Body& b, const Insn& i);          // whether the next instruction comes after this one
    bool returns(uint32_t size, uint32_t next);
    void call(Body& b, uint32_t to);
    void jump(Body& b, uint32_t at, uint32_t to, bool always);
    bool stays(const Body& b, uint32_t at, uint32_t to, bool always) const;
    void leave(uint32_t to);
    void constant(Body& b, const Insn& i);

    // resolve.cpp: every bctr of a function
    void resolve(Body& b);
    void take(Body& b, uint32_t at, const Jump& found);
    void look_behind(Body& b);
    void finish(const Body& b);
    bool take_later();
    bool revisit();
    bool absorb();

    std::vector<uint32_t> waiting_;             // starts to follow
    std::set<uint32_t> later_;                  // places outside a function that something jumped to: starts, if nobody else gets there
    std::map<uint32_t, std::map<uint32_t, Jump>> moved_;        // jumps of a function that turned out to be two, by the start of the second
    std::vector<uint32_t> absorbing_;           // functions with a lost bctr: what follows them may be theirs
    std::unordered_set<uint32_t> absorbed_;
    std::map<uint32_t, uint32_t> whole_;        // flat functions of the configuration: address, size
};

// ---- where functions start
void find_helpers(Explorer& e);                 // helpers.cpp: the compilers' routines that save and restore registers, one start per label
void add_known(Explorer& e);                    // seeds.cpp: what the loader and the configuration say
void add_pointers(Explorer& e);                 //            Program::pointers
bool add_mentions(Explorer& e, bool data);      //            words of data, and pairs of instructions, that look like the address of a function. Whether any was one
// Calls f(address in data, address of code) for every word that may be a pointer to a function. For all of them: also words that no function pointer looks like.
void each_mention(const Explorer& e, bool all, const std::function<void(uint32_t, uint32_t)>& f);
// gaps.cpp: code that nothing names. `all`: not only what makes a stack frame. Whether any was a function.
bool fill_gaps(Explorer& e, bool all);

// trial.cpp: whether code that nobody has come to is a function, from this address on: every path goes over instructions and ends as functions do.
struct Trial { bool function = false; uint32_t end = 0; };
Trial try_function(const Explorer& e, uint32_t start);

// ---- what comes of it
void write_functions(Explorer& e);              // extents.cpp:   Unit::functions, Unit::jump_tables
void find_constants(Explorer& e);               // constants.cpp: Unit::gqr_known, Unit::pipe_stores

}  // namespace nue::legacy::ppc::tool::analysis
