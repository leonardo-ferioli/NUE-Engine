// poll and select. Files and devices are always ready; what can make a title wait is what other parts of the console handed over (sockets), and those are
// asked through their own poll().
#include "files/descriptors.hpp"
#include "files/functions.hpp"
#include "threads/wait_queue.hpp"

#include "nue/core.h"

#include <algorithm>
#include <array>
#include <vector>

namespace nue::legacy::ps4::system::files {
namespace {

struct Watched { FileRef file; int32_t wanted = 0, happened = 0; };     // PollEvent, and of `wanted` only kPollIn and kPollOut

// Microseconds. One can be waited for, though not for ever: the thread may be asked for something. Of many, one after the other gets a moment.
constexpr int64_t kOneSlice = 100'000, kManySlice = 1'000;

int64_t deadline_after(int64_t microseconds) {                           // -1: never
    const int64_t now = nue_time_ns();
    return microseconds < 0 || microseconds > (kForever - now) / 1000 ? kForever : now + microseconds * 1000;
}

bool look_at(std::vector<Watched>& all) {
    bool any = false;
    for (Watched& w : all) {
        const int64_t happened = w.file->ready(w.wanted, 0);
        w.happened = happened < 0 ? int32_t(kPollError) : int32_t(happened);
        any |= w.happened != 0;
    }
    return any;
}

// Until something has happened or the time is over.
void wait_ready(std::vector<Watched>& all, int64_t timeout_us) {
    Pthread& t = self();
    const int64_t deadline = deadline_after(timeout_us);
    std::vector<Watched*> slow;
    for (Watched& w : all) if (w.file->foreign() && w.file->foreign()->poll) slow.push_back(&w);
    for (size_t turn = 0;; ++turn) {
        cancellation_point(t);
        if (look_at(all)) return;
        const int64_t now = nue_time_ns();
        if (now >= deadline) return;
        if (slow.empty()) {
            Waiter w(t);                                                 // in no queue: only the time, or another thread's interrupt(), ends it
            park(w, deadline);
        } else {
            const int64_t left = deadline == kForever ? kOneSlice : std::max<int64_t>((deadline - now) / 1000, 1);
            Watched& w = *slow[turn % slow.size()];
            w.file->ready(w.wanted, std::min(left, slow.size() == 1 ? kOneSlice : kManySlice));
        }
    }
}

int64_t poll_entries(PollEntry* entries, uint32_t count, int32_t timeout_ms) {
    cancellation_point(self());
    if (count > uint32_t(kMaxDescriptors) || timeout_ms < -1) return -kEINVAL;
    if (count && !entries) return -kEFAULT;
    std::vector<Watched> all;
    std::vector<PollEntry*> whose;
    int64_t bad = 0;
    for (uint32_t i = 0; i < count; ++i) {
        PollEntry& e = entries[i];
        e.happened = 0;
        if (e.descriptor < 0) continue;                                  // a title that has an entry to spare writes -1
        FileRef file = descriptors().get(e.descriptor);
        if (!file) { e.happened = kPollInvalid; ++bad; continue; }
        const int32_t in = e.wanted & (kPollIn | kPollInNormal | kPollInBand | kPollUrgent) ? kPollIn : 0;
        const int32_t out = e.wanted & (kPollOut | kPollOutBand) ? kPollOut : 0;
        all.push_back({std::move(file), in | out});
        whose.push_back(&e);
    }
    if (bad) look_at(all); else wait_ready(all, timeout_ms < 0 ? -1 : int64_t(timeout_ms) * 1000);
    int64_t ready = bad;
    for (size_t i = 0; i < all.size(); ++i) {
        const int32_t h = all[i].happened, wanted = whose[i]->wanted;
        int32_t told = h & (kPollError | kPollHungUp);
        if (h & kPollIn) told |= wanted & (kPollIn | kPollInNormal);
        if ((h & kPollOut) && !(h & kPollHungUp)) told |= wanted & kPollOut;                      // nobody can write to who has hung up
        whose[i]->happened = int16_t(told);
        ready += told != 0;
    }
    return ready;
}

int64_t select_sets(int32_t count, uint64_t* readable, uint64_t* writable, uint64_t* exceptional, int64_t timeout_us) {
    cancellation_point(self());
    if (count < 0 || count > kMaxDescriptors) return -kEINVAL;
    const std::array<uint64_t*, 3> sets{readable, writable, exceptional};
    const std::array<int32_t, 3> wanted{kPollIn, kPollOut, 0};
    const std::array<int32_t, 3> counts{kPollIn | kPollHungUp | kPollError, kPollOut | kPollHungUp | kPollError, kPollUrgent | kPollError};
    std::vector<Watched> all;
    std::vector<int32_t> numbers;
    for (int32_t d = 0; d < count; ++d) {
        const uint64_t bit = uint64_t(1) << (d % 64);
        int32_t asked = 0;
        bool in_any = false;
        for (size_t s = 0; s < sets.size(); ++s) if (sets[s] && (sets[s][d / 64] & bit)) { asked |= wanted[s]; in_any = true; }
        if (!in_any) continue;
        FileRef file = descriptors().get(d);
        if (!file) return -kEBADF;
        all.push_back({std::move(file), asked});
        numbers.push_back(d);
    }
    wait_ready(all, timeout_us);
    // The words that hold `count` bits are written, like FreeBSD does, and only now: an error leaves the sets alone.
    std::array<std::array<uint64_t, size_t(kMaxDescriptors) / 64>, 3> answer{};
    int64_t ready = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        const int32_t d = numbers[i];
        const uint64_t bit = uint64_t(1) << (d % 64);
        for (size_t s = 0; s < sets.size(); ++s) {
            if (!sets[s] || !(sets[s][d / 64] & bit) || !(all[i].happened & counts[s])) continue;
            answer[s][size_t(d / 64)] |= bit;
            ++ready;
        }
    }
    for (size_t s = 0; s < sets.size(); ++s) if (sets[s]) std::copy_n(answer[s].begin(), (size_t(count) + 63) / 64, sets[s]);
    return ready;
}

}  // namespace

int32_t poll(PollEntry* entries, uint32_t count, int32_t timeout_ms) { return posix(poll_entries(entries, count, timeout_ms)); }

int32_t select(int32_t count, uint64_t* readable, uint64_t* writable, uint64_t* exceptional, const Timeval* timeout) {
    if (timeout && (timeout->seconds < 0 || timeout->microseconds < 0 || timeout->microseconds >= 1'000'000)) return posix(-kEINVAL);
    constexpr int64_t kLongest = 100'000'000;                            // seconds; FreeBSD refuses more
    if (timeout && timeout->seconds > kLongest) return posix(-kEINVAL);
    return posix(select_sets(count, readable, writable, exceptional, timeout ? timeout->seconds * 1'000'000 + timeout->microseconds : -1));
}

int32_t pselect(int32_t count, uint64_t* readable, uint64_t* writable, uint64_t* exceptional, const Timespec* timeout, const void*) {
    if (!timeout) return select(count, readable, writable, exceptional, nullptr);
    if (timeout->nanoseconds < 0 || timeout->nanoseconds >= 1'000'000'000) return posix(-kEINVAL);
    const Timeval microseconds{timeout->seconds, (timeout->nanoseconds + 999) / 1000};
    if (microseconds.microseconds == 1'000'000) {
        const Timeval next{timeout->seconds + 1, 0};
        return select(count, readable, writable, exceptional, &next);
    }
    return select(count, readable, writable, exceptional, &microseconds);
}

}  // namespace nue::legacy::ps4::system::files
