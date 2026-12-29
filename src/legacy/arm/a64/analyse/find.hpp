// The whole module: which functions it has. Each is examined by itself, what it calls and where it leaves to gives new ones, and what is learnt about one (it never comes
// back, it begins in the middle of another) sends others round again, until nothing changes.
#pragma once
#include "a64/analyse/examine.hpp"

#include <memory>

namespace nue::legacy::arm::tool::a64::find {

class Finder {
public:
    explicit Finder(Unit& unit) : unit_(unit), module_(unit.program, unit.options), pools_(workers()) {}
    Analysis run();

private:
    // What says that a function begins somewhere. The first four are no proof.
    enum class Source : uint8_t { Code, Gap, Address, Pointer, Listed, Stub, Symbol, Option, Unwound };        // Code: nothing but the code of others that goes there. Listed: a guess of the loader
    static bool certain(Source s) { return s > Source::Listed; }
    struct Start {
        uint32_t size = 0;                              // 0: nobody says
        Source source = Source::Code;
        bool hard = false;                              // something calls it or names it, so what stands before it ends here. Else code of another function only goes there
        bool guess = false;                             // nothing that is certain leads to it
        bool part = false;                              // it lies in the function `outer`, which goes on past it
        bool again = false;                             // something about it changed: look again
        bool wanted = false;                            // sweep() has been here
        uint32_t outer = 0;
        uint32_t next = 0, next_hard = 0, limit = 0;    // of the last plan: what begins behind it, and how far it may go
        std::unique_ptr<Found> found;
    };
    using Starts = std::map<uint32_t, Start>;

    // ---- where functions begin (functions.cpp)
    void gather();                                      // the unwind tables, the program's own list, the options, stubs
    void stubs();
    bool add(uint32_t offset, uint32_t size, bool hard, bool guess, Source source = Source::Code);             // is it new, or more certain than before?

    // ---- until nothing changes (find.cpp)
    void settle();
    std::vector<uint32_t> plan();                       // the functions to look at; each knows its limit then
    Task task(uint32_t offset, const Start& s) const;
    void take(uint32_t offset, Found found);
    bool behave();                                      // who comes back, who skips a word: true when callers have to be looked at again
    bool plausible(const Found& f, bool strict) const;
    bool sweep();                                       // takes back what only a mistake led to: true when something has to be looked at again

    // ---- functions that nothing calls (gaps.cpp)
    bool pointed();                                     // relocations, and addresses that code makes
    bool gaps();
    void cover();                                       // marks what functions reach
    const Start* owner(uint32_t offset) const;          // the function that a place lies in

    // ---- the answer (report.cpp)
    std::set<uint32_t> twice() const;
    Analysis answer();
    void say(const Analysis& a);
    std::string lines(const Unresolved& u) const;

    Unit& unit_;
    Module module_;
    std::vector<Pool> pools_;
    Starts starts_;
    bool hardened_ = false;                             // in the last plan something became a function of its own, so that others end there
    std::set<uint32_t> rejected_;                       // guesses that turned out to be none
    std::set<uint32_t> twice_names_;                    // setjmp and its relatives, and stubs of them
    std::vector<uint32_t> unread_;                      // places between functions with words that are no padding and no function
    uint32_t rounds_ = 0, sweeps_ = 0;
};

}  // namespace nue::legacy::arm::tool::a64::find
