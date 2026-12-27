// All functions of a program. A flat image says where one of them begins, if that; the others are found from it:
//   seeds.cpp            the entry point, the configuration, the program's own list, whatever a function that is known calls or jumps to, the vectors of the processor
//   seeds_guess.cpp      32-bit numbers in literals and data that point at something that reads like a function, and what nobody reached between two functions
// until nothing new is found. What is guessed is tried first, with everything it calls: at the first thing that looks wrong, none of it was there.
#pragma once

#include "analyse/walk.hpp"

#include <deque>

namespace nue::legacy::sh::recomp::discovery {

using Found = GuestFunction::Found;

struct Entry {
    Found found = Found::known;
    std::string name;
    uint32_t size = 0;                                           // 0: nobody said it
    bool guess = false;                                          // it has to be without a flaw
    bool sure = true;                                            // somebody named it, or code that is sure leads here. The others go without a word when they turn out not to be code; these are problems then
};

struct Section {
    std::unique_ptr<SectionMap> map;
    const SectionConfig* config = nullptr;
    std::map<uint32_t, Entry> entries;                           // functions, by address
    std::map<uint32_t, Walk> walks;                              // the same, followed
    std::map<uint32_t, FoundTable> tables;                       // of all of them, by the jump
    std::map<uint32_t, std::set<uint32_t>> asked;                // labels that somebody else needs in a function (labels.cpp)
    std::set<uint32_t> landings;                                 // what the configuration cannot know: addresses that data names in the middle of a function
    std::set<uint32_t> rejected;                                 // tried, and no function: worth another look when more is known
    std::set<uint32_t> dropped;                                  // was one, until something else was found
    std::map<uint32_t, unsigned> again;                          // how often a function was followed once more because of what its registers hold on entry
    std::set<uint32_t> fresh;                                    // functions that began since the last look at who runs into them
    std::set<uint32_t> gone;                                     // and those that are none any more: who jumped to them has to be followed again too
};

class Discovery {
public:
    Discovery(const Program& program, const Config& config, Problems& problems);
    void run();

    const Program& program;
    const Config& config;
    std::vector<Section> sections;                               // as Program::sections; those without code have a map and nothing else

    // An address that code of section `from` names: where it is. The same section, or the only resident one. False: outside of the program, or it cannot be told.
    bool locate(uint32_t from, uint32_t address, uint32_t* section, uint32_t* at) const;
    // A function begins there. False when that is known already.
    bool add(uint32_t section, uint32_t address, Found found, bool sure, const std::string& name = "", uint32_t size = 0);
    bool in_sure_code(uint32_t section, uint32_t address) const; // a function that is sure has this instruction

private:
    void known();                                                // seeds.cpp
    void settle();
    Walk follow(uint32_t section, uint32_t address, const Kept& kept);
    void commit(Walk walk);
    void goes_to(uint32_t from, uint32_t address, Found found, bool sure);
    void make_sure(uint32_t section, uint32_t address);
    bool follow_again();
    std::vector<std::map<uint32_t, Kept>> kept_on_entry() const;
    bool vectors();
    bool handlers();
    void report_problems();

    bool guess(uint32_t section, uint32_t address, Found found, size_t least);           // seeds_guess.cpp
    bool sound(const Section& s, const Walk& w) const;
    bool pointers();
    bool gaps();
    bool taken();

    Problems& problems_;
    std::deque<std::pair<uint32_t, uint32_t>> queue_;
    std::set<std::pair<uint32_t, uint32_t>> maybe_;              // (section, address): called from a program that cannot say which of several sections is there
};

}  // namespace nue::legacy::sh::recomp::discovery
