// One function: the words that code gets to from its entry, as blocks with the ways between them, and what leaves it.
#pragma once
#include "a64/analyse/code.hpp"
#include "a64/analyse/memory.hpp"

namespace nue::legacy::arm::tool::a64::find {

struct Pad { uint32_t at = 0, from = 0, to = 0; };                      // a landing pad, and the calls [from, to) whose exceptions arrive there

// What is known about the module while its functions are looked at. Written only between two rounds, when no thread reads it.
struct Module {
    explicit Module(const Program& program, const Options& options) : program(program), options(options), code(program, options.data), memory(program), marks(code.count(), 0) {}
    enum Mark : uint8_t {
        Silent = 1,             // a function begins there, and nobody comes back from a call of it
        OverWord = 2,           // a function begins there that comes back behind a word of data which stands after the call
        Reached = 4,            // some function gets there
        Constant = 8,           // read as a table or a literal
        Target = 16,            // a computed jump goes there
        Owned = 32,             // inside a function whose size is known
    };
    const Program& program;
    const Options& options;
    Code code;
    Memory memory;
    std::vector<uint8_t> marks;                                         // one for each word of `code`
    std::map<uint32_t, std::vector<Pad>> pads;                          // by the function whose unwind record names them
    std::map<uint32_t, uint32_t> stubs;                                 // offset of a stub, number of its import

    bool marked(int64_t offset, uint8_t mark) const { return code.has(offset) && marks[code.number(uint32_t(offset))] & mark; }
    void mark(uint32_t offset, uint8_t mark) { if (code.has(offset)) marks[code.number(offset)] |= mark; }
    void mark(uint32_t from, uint64_t to, uint8_t mark) {               // [from, to), as far as it is code
        const Code::Region* const r = code.region(from);
        if (r) for (uint64_t o = from & ~3u; o < to && o < r->end; o += 4) marks[r->first + size_t(o - r->begin) / 4] |= mark;
    }
};

using Targets = std::map<uint32_t, std::set<uint32_t>>;                 // of the computed jumps, by the offset of the br

struct Graph {
    enum Way : uint8_t { Always, Taken, NotTaken };                     // how a block is left for the next
    struct In { uint32_t block; Way way; };
    struct Block {
        uint32_t first = 0, last = 0;                                   // its first and its last word
        std::vector<In> in;
        bool entered = false;                                           // also from places that the function does not show
    };
    uint32_t start = 0, end = 0;                                        // end: behind the furthest word that is reached
    std::vector<uint8_t> here;                                          // one for each word from start: 0 not reached, 1 reached, 2 and a block begins there
    std::vector<Block> blocks;                                          // by address
    std::vector<uint32_t> calls;                                        // every bl
    std::vector<uint32_t> jumps, returns;                               // every br, every ret
    std::vector<uint32_t> over_word;                                    // each bl with a word of data behind it
    std::vector<uint32_t> bad, data, stops;                             // words that are no instruction; declared data; udf and brk
    std::set<int64_t> leaves;                                           // where it goes outside itself, but for calls
    bool falls = false;                                                 // the word before the limit goes on into the one behind it
    bool reaches(int64_t offset) const { return offset >= start && offset < int64_t(end) && here[size_t(offset - start) / 4]; }
    uint32_t block_of(uint32_t offset) const;                           // the number of the block that holds a reached word
    bool behind_call(const Code& code, uint32_t offset) const;          // nothing but a call before it leads there
};

// Follows the code from `start`, and from `roots` that lie in [start, limit), as long as it stays below `limit`.
Graph walk(const Module& module, uint32_t start, uint32_t limit, const std::set<uint32_t>& roots, const Targets& targets);

}  // namespace nue::legacy::arm::tool::a64::find
