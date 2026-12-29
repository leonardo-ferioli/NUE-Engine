// The title's address space as a list of ranges: what the console's kernel keeps for each mapping. Nothing here touches memory.
//
// A range is what queries show: a piece of one mapping with one protection and one name. Changing part of a range splits it, and pieces that are equal again become one, as the
// console does. Two mappings that only lie next to each other join when the kernel cannot tell them apart: direct memory whose physical addresses go on too, and reservations;
// two flexible mappings stay two, because each has pages of its own.
#pragma once
#include "memory/memory.hpp"
#include "memory/types.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace nue::legacy::ps4::system::memory {

enum Trait : uint8_t {
    kCharged = 1,                                                       // counts in the budget of flexible memory
    kCommitted = 2,                                                     // Pool: these blocks have memory
    kForeign = 4,                                                       // another part of the layer has it from the bridge and gives it back itself (note_range)
    kFileView = 8,                                                      // pages of a file
    kNeverWritable = 16,                                                // a shared view of a file that is open for reading only
};

struct Range {
    uint64_t address = 0, bytes = 0;
    RangeKind kind = RangeKind::Free;
    uint32_t protection = 0;
    uint64_t object = 0;                                                // the pieces of one mapping have the same; 0: it joins any equal neighbour
    uint64_t offset = 0;                                                // Direct: physical address of the first byte. Others: distance from the start of the object
    int32_t memory_type = 0;                                            // Pool: of these blocks. Of direct memory the other book knows it
    uint8_t traits = 0;
    std::string name;

    uint64_t end() const { return address + bytes; }
    bool has(uint8_t trait) const { return (traits & trait) != 0; }
};

class RangeBook {
public:
    const Range* at(uint64_t address) const;                            // null: nothing is there
    const Range* after(uint64_t address) const;                         // the first that begins behind it
    std::vector<Range> parts(uint64_t first, uint64_t end) const;       // what there is between them, cut to size
    const std::map<uint64_t, Range>& all() const { return ranges_; }    // by address
    uint64_t charged() const { return charged_; }
    uint64_t charged(uint64_t first, uint64_t end) const;

    void set(Range r);                                                  // whatever was there goes
    void erase(uint64_t first, uint64_t end);
    // Calls f(Range&) for each range between them, split at both ends. It may change protection, memory type, name and kCommitted, and nothing else.
    template <class F> void change(uint64_t first, uint64_t end, F&& f) {
        split(first);
        split(end);
        for (auto it = ranges_.lower_bound(first); it != ranges_.end() && it->first < end; ++it) f(it->second);
        join(first, end);
    }

private:
    void split(uint64_t at);
    void join(uint64_t first, uint64_t end);

    std::map<uint64_t, Range> ranges_;
    uint64_t charged_ = 0;
};

}  // namespace nue::legacy::ps4::system::memory
