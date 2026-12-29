// The title's memory: the two books and what the bridge's window is asked for, always together. Every function here is called with Books::mutex held, answers 0 or an errno of the
// console (errors.hpp), and has changed nothing when it fails, except where it says so. The arguments are checked already: whole pages, no overflow.
//
// The console reads what the title gives it in many small ways that differ from function to function; those are in the files with the functions (functions.hpp).
#pragma once
#include "memory/direct_book.hpp"
#include "memory/range_book.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"

#include <cstdint>
#include <map>
#include <mutex>
#include <vector>

namespace nue::legacy::ps4::system::memory {

struct Books {
    std::mutex mutex;                                                   // held while the bridge changes pages, too: that may wait for whoever reads them through hold_memory
    RangeBook ranges;
    DirectBook direct;
    PoolBlocks blocks;
    std::map<uint64_t, std::vector<uint64_t>> pools;                    // by Range::object: the physical address of each 64 KiB; kNowhere: not committed
    uint64_t last_object = 0;
};
Books& books();
const Space& window();                                                  // the bridge's, made for this model of the console if nobody has needed memory yet

struct Request {
    uint64_t address = 0, bytes = 0;                                    // `address`: where, with kMapFixed; else the first place to try, 0: the console's own
    uint32_t protection = 0, flags = 0;                                 // MapFlag: kMapFixed, kMapNoOverwrite, kMapNoCoalesce and kMapStack count here
    uint64_t alignment = kPage;
    const char* name = "anon";
    int32_t over_budget = kENOMEM;                                      // the answer when flexible memory is short
};
// They map and put the address into the request. What was at a fixed address goes, unless kMapNoOverwrite says that it must not. When the host itself runs out of memory in the
// middle, what was there is gone as well, and the addresses are free.
int32_t map_direct(Books& b, Request& r, uint64_t physical, int32_t memory_type);
int32_t map_flexible(Books& b, Request& r, uint64_t budget, uint8_t traits);                       // `traits`: kCharged if it counts, kFileView, kNeverWritable
int32_t map_nothing(Books& b, Request& r);                              // address space only
int32_t map_pool(Books& b, Request& r);

int32_t unmap(Books& b, uint64_t first, uint64_t end);                  // holes are fine; a part of a pool is not
int32_t protect(Books& b, uint64_t first, uint64_t end, uint32_t protection);
int32_t protect_type(Books& b, uint64_t first, uint64_t end, int32_t memory_type, uint32_t protection);
int32_t release_direct(Books& b, uint64_t start, uint64_t end);         // and every mapping of it

int32_t commit_blocks(Books& b, uint64_t first, uint64_t end, int32_t memory_type, uint32_t protection);
int32_t decommit_blocks(Books& b, uint64_t first, uint64_t end);
int32_t move_blocks(Books& b, uint64_t to, uint64_t from, uint64_t bytes);

// An address where some of these physical bytes are shown, other than between `first` and `end`. 0: there is none.
uint64_t shown_elsewhere(const Books& b, uint64_t physical, uint64_t bytes, uint64_t first, uint64_t end);

}  // namespace nue::legacy::ps4::system::memory
