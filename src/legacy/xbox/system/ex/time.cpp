// KeTickCount, KeInterruptTime, KeSystemTime: what the console's clock interrupt counts up a thousand times a second. Compiled code reads them without a call, so they have to
// move by themselves: an event of the processor does it at every full millisecond. Between two instructions of the title all of them change at once, so a reader never sees
// High1Time and High2Time differ. The functions that tell the time (KeQuerySystemTime, KeQueryPerformanceCounter) look at the clock and are up to a millisecond ahead.
#include "ex/ex.hpp"

#include <chrono>
#include <stdexcept>
#include <thread>

namespace nue::legacy::xbox::system::ex {
namespace {
constexpr uint32_t kInterruptTime = 120, kSystemTime = 154, kTickCount = 156, kTimeIncrement = 157;
constexpr uint64_t kTick = 1'000'000;                               // nanoseconds
constexpr uint32_t kUnits = 10'000;                                 // of 100 ns in one of them

struct Ticker {
    Processor* processor = nullptr;
    uint64_t number = 0;                                            // of the event
    uint32_t quiet = 0;                                             // ticks since somebody else asked for a time
    ~Ticker() { if (number) processor->cancel(number); }
};

void set(KSystemTime& t, uint64_t value) {
    t.High2Time = int32_t(value >> 32);
    t.LowPart = uint32_t(value);
    t.High1Time = int32_t(value >> 32);
}

// The processor notices when every thread waits and no event is left. With this one there is always one left, so on a clock that jumps from event to event a title whose
// threads wait for each other would run for ever: half an hour of the console's time in which nobody asks for a time (a wait, a timer, a chip's next picture) is the end of it.
// Before that, other threads of the host get some real time to bring something.
void watch(Ticker& t, uint64_t before) {
    constexpr uint32_t kSilence = 30 * 60 * 1000, kPatience = 200;
    const bool idle = t.processor->current().priority < 0;
    t.quiet = idle && t.number == before + 1 ? t.quiet + 1 : 0;
    if (t.quiet < kSilence) return;
    if (t.quiet > kSilence + kPatience) throw std::runtime_error("xbox: every thread waits, and nothing is left that could wake one");
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void tick(Kernel& k) {
    const uint64_t milliseconds = k.processor().now() / kTick, interrupt = milliseconds * kUnits;
    *k.variable<uint32_t>(kTickCount) = uint32_t(milliseconds);
    set(*k.variable<KSystemTime>(kInterruptTime), interrupt);
    set(*k.variable<KSystemTime>(kSystemTime), k.system_time_at_start + interrupt);
    refresh_internals(k);

    Ticker& t = k.state<Ticker>();
    const uint64_t before = t.number;
    t.number = k.processor().at((milliseconds + 1) * kTick, [&k] { tick(k); });
    if (k.bridge.clock().stepped()) watch(t, before);
}
}  // namespace

void add_time(Kernel& k) {
    k.add_variable(kTickCount, 4);
    k.add_variable(kInterruptTime, sizeof(KSystemTime));
    k.add_variable(kSystemTime, sizeof(KSystemTime));
    *k.ptr<uint32_t>(k.add_variable(kTimeIncrement, 4)) = kUnits;
    k.state<Ticker>().processor = &k.processor();
    tick(k);
}

}  // namespace nue::legacy::xbox::system::ex
