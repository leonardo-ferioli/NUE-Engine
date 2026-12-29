// One function, looked at by itself: everything that its own code says. Any number of threads do this at the same time.
#pragma once
#include "a64/analyse/jumptables.hpp"
#include "a64/analyse/returns.hpp"

#include <algorithm>

namespace nue::legacy::arm::tool::a64::find {

struct Task {
    uint32_t start = 0, limit = 0;                      // it may not go to `limit` or beyond
    bool sized = false;                                 // everything below `limit` is the function's, whether something is seen to get there or not
    std::set<uint32_t> roots;                           // places in it that are entered from elsewhere: landing pads, return points
    std::vector<Pad> pads;
    Targets told;                                       // of jumps that somebody else resolved
};

struct Found {
    uint32_t start = 0, limit = 0;
    uint32_t end = 0;                                   // behind the last word that is reached
    uint32_t words = 0;                                 // how many are
    std::vector<uint32_t> calls;                        // every bl
    std::vector<uint32_t> over_word;                    // those with a word of data behind them
    std::vector<uint32_t> jumps;                        // every br
    std::vector<int64_t> leaves;                        // where it goes outside itself, but for calls
    bool falls = false;                                 // the last of these is what stands behind it: it just goes on there
    Returns returns;
    Jumps tables;
    std::set<uint32_t> labels, spins;
    std::set<uint32_t> own;                             // places in it whose address it stores: something comes back there later
    std::vector<uint32_t> addresses;                    // places of code outside it whose address it makes
    std::vector<std::pair<uint32_t, uint32_t>> runs;    // [from, to) of the reached words
    std::vector<std::pair<uint32_t, uint32_t>> constants;       // offset and bytes of tables and literals that lie between code
    struct Word { uint32_t at; bool behind_call; };
    std::vector<Word> bad;                              // reached, and no instruction; or a word of zeros
    std::vector<uint32_t> data;                         // reached, and declared to be data
    int64_t through = -1;                               // it does nothing but go there: a thunk, a veneer
    bool turns = false;                                 // a `b` back into itself: an endless loop, or one that is left in the middle
};
Found examine(const Module& module, const Task& task, Pool& pool);

// The offset of the call's return: behind the word, when there is one.
inline uint32_t return_of(const Found& f, uint32_t call) { return call + (std::binary_search(f.over_word.begin(), f.over_word.end(), call) ? 8 : 4); }

}  // namespace nue::legacy::arm::tool::a64::find
