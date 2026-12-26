// Reservations that the PowerPC threads and the SPUs share: lines of 128 bytes. lwarx / stwcx. of recompiled code and GETLLAR / PUTLLC of the SPUs meet here, so
// that a store by one side breaks the reservation of the other.
#pragma once
#include <cstdint>

namespace nue::legacy::ps3 {

inline constexpr uint32_t kLine = 128;

class LockLines {
public:
    virtual ~LockLines() = default;
    // PowerPC: stores `bytes` (4 or 8) at `address` if they still hold `expected`; in one step with regard to every store of a line below. Values as in memory.
    virtual bool store_conditional(uint32_t address, uint64_t expected, uint64_t value, uint32_t bytes) = 0;
    // SPU: copies a line that no line store is writing. `stamp` identifies what was read.
    virtual uint64_t load_line(uint32_t address, void* to) = 0;
    // Stores the line if memory still holds `seen` (what load_line gave) and its stamp has not moved. false: the reservation was lost.
    virtual bool store_line_conditional(uint32_t address, const void* seen, uint64_t stamp, const void* from) = 0;
    virtual void store_line(uint32_t address, const void* from) = 0;                         // PUTLLUC: always
    // A thread that waits for a line to change (the "lock line reservation lost" event): returns when it did, or after `microseconds`.
    virtual bool wait_changed(uint32_t address, const void* seen, uint32_t microseconds) = 0;
    virtual void written(uint32_t address, uint32_t bytes) = 0;                              // a DMA transfer or the host wrote here: wakes the waiting
};

}  // namespace nue::legacy::ps3
