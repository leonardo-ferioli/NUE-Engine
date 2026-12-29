// What a thread found last. Calls through pointers go to the same few hundred places again and again, and for those one look at 16 bytes of the thread's own is enough.
//
// Every change of an A64Code gives it a new number, which no A64Code in the process had before. A thread that sees another number than the one its answers were found under
// forgets them all. It reads the number before it searches, so an answer from the middle of a change is kept under the number that the change is about to replace.
#pragma once
#include "nue_legacy/arm/a64/context.h"

#include <atomic>

namespace nue::legacy::arm::a64_run {

struct Cache {
    static constexpr uint32_t kSlots = 1024;                                // 16 KB for each thread that runs guest code
    struct Slot { uint64_t address; A64Function function; };
    uint64_t number;                                                        // 0: of no table
    Slot slots[kSlots];

    Slot& slot(uint64_t address) { return slots[(address >> 2 ^ address >> 12) % kSlots]; }
};
extern thread_local constinit Cache t_cache;                                // constinit: whoever uses it need not ask whether it is made yet

class Number {
public:
    uint64_t now() const { return number_.load(std::memory_order_acquire); }
    void change() { number_.store(next(), std::memory_order_release); }     // after the change
private:
    static uint64_t next() {
        static std::atomic<uint64_t> last{0};
        return last.fetch_add(1, std::memory_order_relaxed) + 1;
    }
    std::atomic<uint64_t> number_{next()};
};

}  // namespace nue::legacy::arm::a64_run
