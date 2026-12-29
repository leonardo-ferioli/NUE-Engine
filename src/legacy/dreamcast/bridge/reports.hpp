// What goes to the log once each. A program asks an address that nobody answers again and again, and the first time says it all.
#pragma once

#include <cstdint>
#include <unordered_set>

namespace nue::legacy::dreamcast::bridge {

class Once {
public:
    explicit Once(unsigned most) : most_(most) {}
    void limit(unsigned most) { most_ = most; }
    // True the first time for a key, as long as there is room.
    bool first(uint64_t key) { return said_.size() < most_ && said_.insert(key).second; }
    bool full() const { return said_.size() >= most_; }            // what was just said is the last of its kind
private:
    unsigned most_;
    std::unordered_set<uint64_t> said_;
};

struct Reports {
    Once unclaimed{256};                                           // accesses that no module answers: address, bit 32 for a write
    Once rom{32};                                                  // reads of the boot ROM that a module does answer
    Once lines{16};                                                // interrupts without a controller
    Once chip{16};                                                 // parts of the processor that are accepted and do nothing, by the top byte of their address
    Once traps{16};                                                // trapa where the console would start again
    Once waits{16};                                                // by address: something waits, and nothing is armed on the clock
};

// The part of the console at a physical address, or at one of the processor's own from 0xE0000000: the table in dreamcast/dreamcast.hpp in words.
const char* area_name(uint32_t address);

}  // namespace nue::legacy::dreamcast::bridge
