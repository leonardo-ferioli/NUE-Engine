// All functions of a program: from its entries along calls and jumps, then what only a pointer names, until nothing new turns up. Each function is walked by itself
// (walk.hpp), and walked again when something is learnt that changes it: that another function begins in its middle, or that one it calls does not come back.
#pragma once
#include "a32/analyse/walk.hpp"

#include <array>
#include <memory>

namespace nue::legacy::arm::tool::a32 {

// Which functions an instruction belongs to. Mostly one; a tail that several share belongs to each.
class Cover {
public:
    void add(uint32_t key, uint32_t function);                          // of the instruction, of the function
    void remove(uint32_t key, uint32_t function);
    std::vector<uint32_t> of(uint32_t key) const;                       // lowest first
    bool any(uint32_t key) const { return first(key) != kNobody; }
    bool shared(uint32_t key) const { return !more_.empty() && more_.count(key) != 0; }
private:
    static constexpr uint32_t kNobody = 0xFFFFFFFE;                     // no key: ARM code at an address that is no multiple of 4
    using Page = std::array<uint32_t, 3072>;                            // 4 KiB: 1024 ARM instructions, then 2048 of Thumb
    static uint32_t slot(uint32_t key) { return key & 1 ? 1024 + (key >> 1 & 2047) : key >> 2 & 1023; }
    uint32_t first(uint32_t key) const;
    std::unordered_map<uint32_t, std::unique_ptr<Page>> pages_;
    std::map<uint32_t, std::set<uint32_t>> more_;
};

class Finder {
public:
    Finder(Unit& unit, const Image& image) : unit_(unit), image_(image), machine_(image) {}
    Analysis run();

private:
    enum class Source : uint8_t { Program, Options, Loader, Pointer, Word };        // who says that a function begins there. From Loader on it is a guess
    struct Candidate { uint32_t key; std::vector<uint32_t> places; };               // where the words are that name it

    // ---- find.cpp
    void begin();
    void settle();                                                      // walks until nothing changes
    void walk(uint32_t key);
    bool want(uint32_t key, bool sure = true);                          // a function begins there. False: that cannot be. `sure`: also if it was refused as a guess
    void again(uint32_t key) { if (known_.entries.count(key)) dirty_.insert(key); }
    void again_all(const std::set<uint32_t>& keys) { for (const uint32_t key : keys) again(key); }
    void forget(uint32_t key);                                          // what the last walk said
    void sweep();                                                       // away with what no entry reaches, and which functions are proven
    void enter_middle(uint32_t key, uint32_t owner);                    // the guest arrives in the middle of a function
    const CodeFunction* find(uint32_t key) const { const auto it = functions_.find(key); return it == functions_.end() ? nullptr : &it->second.function; }
    std::set<uint32_t> users(uint32_t key) const { const auto it = users_.find(key); return it == users_.end() ? std::set<uint32_t>{} : it->second; }

    // ---- returns.cpp
    bool learn_returns();                                               // who comes back. True: something is different now
    bool learn_frames();                                                // which Thumb "functions" are parts of their callers
    std::set<uint32_t> returns_twice() const;
    void land();                                                        // options.landing_points
    void add_landings(CodeFunction& f, const std::set<uint32_t>& twice) const;      // options.landings

    // ---- shared.cpp
    bool share();                                                       // tails that several functions have, and branches into the middle of others

    // ---- pointers.cpp
    bool follow_relocations();
    bool follow_words();
    bool refuse();                                                      // guesses that turned out to be none
    const char* faults(uint32_t key, const Walked& w) const;            // why this is no function, by what it is itself; null: it may be one
    const char* against(uint32_t key, const Walked& w, bool trial) const;           // the same with what the others say. `trial`: it is not one of them yet
    bool try_out(uint32_t key, size_t least);                           // a walk that leaves nothing behind: could it be a function of `least` instructions?
    bool prologue(uint32_t key) const;
    bool ends_there(uint32_t key) const;                                // the instruction before it does not go on: a function could begin here
    bool behind_a_pool(uint32_t address) const;
    bool fills_a_gap(uint32_t key) const;
    bool like_a_veneer(uint32_t key) const;
    bool beside_a_function(uint32_t place) const;                       // the word next to this one names a function
    bool is_code(uint32_t address) const;                               // some instruction has it
    bool read_as_data(uint32_t address) const { return readers_.any(address | 1); }

    // ---- report.cpp
    void report(Analysis& a);

    Unit& unit_;
    const Image& image_;
    Machine machine_;
    Known known_;
    std::map<uint32_t, Source> roots_;
    std::map<uint32_t, Walked> functions_;
    std::map<uint32_t, uint32_t> walks_;                                // how often: a function that never settles is left alone
    std::set<uint32_t> proven_;
    std::unordered_map<uint32_t, std::set<uint32_t>> users_;            // by key: the functions that call it or go there
    Cover readers_;                                                     // halfwords that code reads as literals or tables, as keys with bit 0, and who does
    std::unordered_map<uint32_t, uint32_t> literals_;                   // values that code loads as literals
    std::unordered_map<uint32_t, uint32_t> table_words_;                // words that are entries of a switch
    Cover cover_;
    std::set<uint32_t> dirty_, refused_;

    // of pointers.cpp, within one pass
    std::unordered_map<uint32_t, std::pair<bool, size_t>> tried_;       // key: does it hold together, instructions
    std::unordered_set<uint32_t> likely_;                               // keys that were accepted, or that begin where a function would

    struct { uint32_t words = 0, dropped = 0, shared = 0; } count_;
};

// Does this look like the first instruction of a function that a compiler made? start.cpp
bool can_start(const Instr& i);
bool odd_code(const Instr& i);                                          // no compiler writes this: evidence of data

}  // namespace nue::legacy::arm::tool::a32
