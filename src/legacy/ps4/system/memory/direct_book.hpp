// The console's direct memory: which parts of it the title has allocated, and their memory types. Physical addresses only. And the part of it that belongs to the memory pools,
// block by block. Nothing here touches memory.
#pragma once
#include "memory/types.hpp"

#include <map>
#include <set>
#include <vector>

namespace nue::legacy::ps4::system::memory {

struct DirectRange { uint64_t start = 0, end = 0; int32_t type = 0; };

class DirectBook {
public:
    // The lowest free place for `bytes` between `from` and `to` at a multiple of `alignment` (a power of two). kNowhere: there is none.
    uint64_t allocate(uint64_t from, uint64_t to, uint64_t bytes, uint64_t alignment, int32_t type);
    void release(uint64_t start, uint64_t end);                         // what is allocated of it
    bool covers(uint64_t start, uint64_t end) const;                    // all of it is allocated
    bool has_type(uint64_t start, uint64_t end, int32_t type) const;    // any of it
    void set_type(uint64_t start, uint64_t end, int32_t type);          // of what is allocated of it
    bool find(uint64_t address, bool or_next, DirectRange& out) const;
    DirectRange largest_gap(uint64_t from, uint64_t to, uint64_t alignment) const;                 // empty: none

private:
    void add(uint64_t start, uint64_t end, int32_t type);

    std::map<uint64_t, DirectRange> ranges_;                            // by start; neighbours of the same type are one
};

// The physical blocks of the memory pools. A block that was used through the processor's caches is "cached" until it is flushed; write-combined memory cannot use it before. Here
// that only decides which blocks are given, and what sceKernelMemoryPoolGetBlockStats counts.
class PoolBlocks {
public:
    void add(uint64_t physical, uint64_t bytes);
    bool owns_any(uint64_t start, uint64_t end) const;
    bool take(size_t count, int32_t type, std::vector<uint64_t>& out);  // false: there are not so many, and nothing is taken
    void give(uint64_t physical, int32_t type);
    void change_type(size_t count, int32_t from, int32_t to);           // of blocks in use
    PoolBlockStats stats() const;

private:
    static bool cached(int32_t type) { return type != kWriteCombineGarlic; }

    std::map<uint64_t, uint64_t> owned_;                                // start, end
    std::set<uint64_t> free_cached_, free_flushed_;                     // the lowest goes first, which keeps neighbours together
    int32_t used_cached_ = 0, used_flushed_ = 0;
};

}  // namespace nue::legacy::ps4::system::memory
