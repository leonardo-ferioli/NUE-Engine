// FPSCR.PR and SZ through one function, in terms of what they were when it was entered: what it does to them until it returns, what they are where it calls somebody, and what they are at every instruction that depends on
// them. What a called function does is taken from its own summary; modes.cpp goes over all functions until no summary changes any more.
#pragma once

#include "analyse/modes_state.hpp"

#include <memory>
#include <set>

namespace nue::legacy::sh::recomp::modes {

struct Summary {
    bool returns = false;                                        // nobody has seen it return yet
    std::array<Word, kGiven> out{};                              // what is where when it does, in terms of its entry
};
bool meet(Summary* into, const Summary& other, std::vector<uint32_t>* lost);

inline constexpr uint32_t kAnyone = 0xFFFFFFFFu;                 // a call that nobody can follow

struct Call {                                                    // or a jump to another function
    uint32_t callee = kAnyone;                                   // index in Analysis::functions
    std::array<std::array<Bit, 2>, kGiven> with{};
};
struct Use { uint32_t address = 0; Bit pr, sz; };                // an instruction that depends on one of them

// What does not change while functions are followed.
struct Shape {
    std::vector<uint32_t> starts;                                // instructions that can be come to otherwise than as a delay slot, in order
    std::vector<uint32_t> meets;                                 // those of them where lines of code meet
    std::vector<uint32_t> strange;                               // labels that nothing in the function leads to: the program returns there by an address that it put together itself
    std::vector<uint32_t> callees;                               // functions that it names
    bool start(uint32_t a) const;
};

// All functions, and what they know of each other.
struct Whole {
    Whole(const Program& program, const Config& config, const Analysis& analysis);

    const Program& program;
    const Config& config;
    const Analysis& analysis;
    std::vector<std::unique_ptr<SectionMap>> maps;               // by section
    std::vector<Shape> shapes;                                   // by function, as everything below
    std::vector<Summary> summaries;
    std::vector<uint8_t> taken;                                  // its address is somewhere in data, or goes where nobody follows it: a call through a pointer can mean it
    std::vector<uint32_t> newly_taken;
    Summary anyone;                                              // what a call through a pointer does: what all of those have in common. The host's own functions change nothing
    bool late = false;                                           // everything that returns has been seen to: what comes after the others is reached by somebody else, in whatever mode

    uint32_t function_at(uint32_t from, uint32_t address) const; // index, or kAnyone
    void take(uint32_t address);                                 // of a function, if there is one
    bool literal(uint32_t section, const Instruction& i, uint32_t* value) const;         // mov.w, mov.l @(disp,PC). False: the program may have changed it
};

class Follower {
public:
    Follower(Whole& whole, uint32_t function);

    void run();                                                  // until nothing changes
    void record(std::vector<Call>* calls, std::vector<Use>* uses);                       // afterwards: goes over all of it once more

    const Summary& summary() const { return summary_; }
    bool asks_anyone() const { return asks_anyone_; }
    const std::set<uint32_t>& called() const { return called_; }

private:
    void drain();
    void line(uint32_t a, State s);
    void come(uint32_t a, const State& s);                       // to a place where lines meet
    void go(uint32_t to, const State& s);                        // wherever that is
    void tail(uint32_t address, State s);
    void leave(State s, const Word& to);                         // returns to the address `to`
    void indirect(const Instruction& i, const Word& target, const State& s);
    bool call(uint32_t callee, uint32_t address, State& s);      // false: nothing comes after it, as far as anybody has seen
    void use(const Instruction& i, const State& s);
    const JumpTable* table_of(uint32_t jump) const;

    // modes_step.cpp: an instruction that is no jump
    void step(State& s, const Instruction& i);
    bool step_memory(State& s, const Instruction& i);
    bool step_fpscr(State& s, const Instruction& i);
    void put(State& s, const Word& address, const Word& value);
    void escape(const Word& w) { if (w.kind == Word::number) whole_.take(w.value); }    // the number goes where nobody follows it
    void escape_lost();

    Whole& whole_;
    const uint32_t index_;
    const GuestFunction& function_;
    const SectionMap& map_;
    const Shape& shape_;
    Summary summary_;
    std::vector<State> at_;                                      // by Shape::meets
    std::vector<uint8_t> reached_;
    std::set<uint32_t> waiting_, called_;
    std::vector<uint32_t> lost_;
    std::vector<Call>* calls_ = nullptr;
    std::vector<Use>* uses_ = nullptr;
    bool asks_anyone_ = false;
};

}  // namespace nue::legacy::sh::recomp::modes
