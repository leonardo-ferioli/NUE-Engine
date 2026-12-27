// All the functions of a program. It begins with what is certain (names, the entry point, the targets of calls) and follows it until nothing new appears; then it asks, in the order of how much each kind of
// hint can be trusted, whether an address that somebody mentions is a function too, and after each one that is, it follows what that one calls.
//
//   seeds.cpp      what is certain, and what follows from it
//   pointers.cpp   relocations, addresses made in registers, words in data; what an address must look like to be believed
//   gaps.cpp       what is left between the functions, and the result
//
// A function is certain or a guess. Certain ones begin where they begin: they end the function before them. A guess never does; if a function that is found later goes over it, it was a part of that one. The words
// of a jump table, for one, look like the addresses of functions until the function with the switch is found. When nothing more is found, what is left of the guesses becomes certain (confirm), with
// everything that follows from it.
#pragma once

#include "analyse/extent.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace nue::legacy::mips::recomp::analyser {

class Analyser {
public:
    Analyser(const Program& program, const Config& config, Problems& problems);
    Analysis run();

private:
    // Where a guess comes from. Each needs more evidence than the one before.
    enum class Source : uint8_t {
        exact,                 // a relocation or a name says that something is there
        pair,                  // an address that code makes with lui and addiu or ori
        word,                  // a word in data that is the address of an instruction
        gap,                   // nobody mentions it
        jump,                  // another guess jumps there: a part of the same function, or not
    };
    struct Found {
        bool certain = false;
        Source source = Source::exact;
        uint32_t size = 0;     // that somebody gave, or 0
        uint32_t end = 0;
        std::set<uint32_t> landings;                             // Extent::landings
        Walk walk;
    };
    using Functions = std::map<uint32_t, Found>;                 // by address, of one code section
    struct Place { unsigned code; uint32_t address, size; };
    struct Word { uint32_t section, address, value; };

    // seeds.cpp
    void seed();
    void start(unsigned c, uint32_t address, uint32_t size = 0);           // a function that is certain
    void reach(unsigned c, const Walk::Transfer& t);                       // a function of section `c` calls or jumps to it
    void suggest(unsigned c, const Walk::Transfer& t);                     // a guess of section `c` jumps to it
    void close();
    bool confirm();
    void visit(unsigned c, uint32_t address);
    Extent extent(unsigned c, uint32_t address, uint32_t size) const;
    Walk look(unsigned c, const Extent& e) const;
    void remember(unsigned c, const Walk& w);
    Functions::iterator containing(unsigned c, uint32_t address);

    // pointers.cpp
    bool land(unsigned c, Functions::iterator in, uint32_t address, Source source);      // consider(), for a piece of a function
    bool exact();
    bool pairs();
    bool words();
    bool consider(unsigned c, uint32_t address, Source source, uint32_t size = 0);       // true when the program has a function more, or one that is certain now
    bool passes(unsigned c, const Walk& w, Source source);
    bool sound(unsigned c, const Walk& w, const Walk::Transfer& t, bool call);
    bool begins(unsigned c, uint32_t address);
    bool after_end(unsigned c, uint32_t address);
    bool in_table(uint32_t section, uint32_t address) const;
    std::vector<unsigned> homes(unsigned c, uint32_t address) const;       // the sections that `address` may mean for code of section `c`

    // gaps.cpp
    bool gaps();
    std::string name_of(unsigned c, uint32_t address, uint32_t size);
    Analysis finish();

    const Program& program_;
    const Config& config_;
    Problems& problems_;
    Image image_;
    std::vector<Functions> found_;                                         // like image_.code
    std::set<std::pair<unsigned, uint32_t>> queue_;                        // functions to look at, or to look at again
    size_t changes_ = 0;                                                   // counts what start() found out
    std::vector<Place> exact_;
    std::set<std::pair<unsigned, uint32_t>> perhaps_;                      // called from outside the overlays that share the address
    std::vector<std::set<uint32_t>> named_;                                // addresses that relocations take, by code section
    std::vector<std::set<uint32_t>> touched_;                              // data between the code, by code section: something loads from it
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> tables_;             // section and address -> end
    std::vector<Word> words_;                                              // words anywhere that are the address of an instruction
    std::vector<KnownFunction> names_;                                     // of the configuration; those that were given away are empty
    std::map<std::pair<uint32_t, uint32_t>, const ProgramSymbol*> symbols_;       // by section and offset: the one that names a function there
};

}  // namespace nue::legacy::mips::recomp::analyser
