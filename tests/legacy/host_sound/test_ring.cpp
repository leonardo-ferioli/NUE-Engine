// The ring between the console's thread and the mix thread: which frames stay when it is full, and that no frame is ever half of one and half of another.
#include "nue_test.h"
#include "push/ring.hpp"

#include <atomic>
#include <cstdint>
#include <thread>

using namespace nue::legacy::host_sound;

namespace {
struct Counted {                                            // frame n is n on one side and -n on the other, at the rate n
    Ring ring;
    uint32_t made = 0;
    uint64_t lost = 0;
    explicit Counted(uint32_t frames) : ring(2, frames) {}
    void write(uint32_t frames, uint32_t keep, uint32_t full, float rate = 48000) {
        lost += ring.write(frames, rate, keep, full, [&](size_t i) { const float n = float(made + uint32_t(i / 2)); return i % 2 ? -n : n; });
        made += frames;
    }
};
}  // namespace

TEST_CASE(in_order) {
    Counted c(100);
    CHECK_EQ(c.ring.size(), 128u);
    float frame[2];
    CHECK(!c.ring.read(frame).any);
    uint32_t next = 0;
    for (int round = 0; round < 200; ++round) {
        c.write(37, 64, 128, float(round));
        CHECK_EQ(c.ring.waiting(), 37u);
        for (int i = 0; i < 37; ++i, ++next) {
            const Ring::Read r = c.ring.read(frame);
            CHECK(r.any && !r.jumped && r.rate == float(round));
            CHECK(frame[0] == float(next) && frame[1] == -float(next));
        }
        CHECK(!c.ring.read(frame).any);
    }
    CHECK_EQ(c.lost, uint64_t(0));
    CHECK_EQ(c.ring.written(), uint64_t(200 * 37));
}

TEST_CASE(full) {
    Counted c(128);
    float frame[2];
    c.write(100, 50, 100);
    CHECK_EQ(c.ring.waiting(), 100u);
    CHECK_EQ(c.lost, uint64_t(0));
    c.write(10, 50, 100);                                   // one too many: cut to 50, the newest
    CHECK_EQ(c.ring.waiting(), 50u);
    CHECK_EQ(c.lost, uint64_t(60));
    Ring::Read r = c.ring.read(frame);
    CHECK(r.any && r.jumped && frame[0] == 60);
    r = c.ring.read(frame);
    CHECK(r.any && !r.jumped && frame[0] == 61);
    c.write(90, 50, 100);                                   // what comes is longer than what may stay: it stays whole, and nothing of the old
    CHECK_EQ(c.ring.waiting(), 90u);
    CHECK_EQ(c.lost, uint64_t(60 + 48));
    r = c.ring.read(frame);
    CHECK(r.any && r.jumped && frame[0] == 110);
    c.write(1000, 50, 100);                                 // longer than the ring: its end
    CHECK_EQ(c.ring.waiting(), 100u);
    CHECK_EQ(c.lost, uint64_t(60 + 48 + 89 + 900));
    r = c.ring.read(frame);
    CHECK(r.any && r.jumped && frame[0] == 1100);
}

TEST_CASE(two_threads) {
    for (const uint32_t full : {8u, 64u}) {                 // the small one overruns all the time: the writer takes frames away from under the reader
        Counted c(full);
        constexpr uint32_t kFrames = 3000000;               // whole numbers up to 16 million are exact
        std::atomic<bool> over{false};
        std::thread writes([&] { for (uint32_t n = 0; c.made < kFrames; ++n) c.write(n % (full / 2) + 1, full / 2, full, float(c.made)); over = true; });
        uint64_t read = 0, torn = 0, back = 0, unsaid = 0;
        int64_t before = -1;
        for (;;) {
            const bool last = over;
            float frame[2];
            const Ring::Read r = c.ring.read(frame);
            if (!r.any) { if (last) break; continue; }
            ++read;
            torn += frame[0] != -frame[1] || r.rate > frame[0] || r.rate + float(full) < frame[0];
            const auto n = int64_t(frame[0]);
            back += n <= before;
            unsaid += (n != before + 1) != r.jumped;
            before = n;
        }
        writes.join();
        CHECK_EQ(torn, uint64_t(0));
        CHECK_EQ(back, uint64_t(0));
        CHECK_EQ(unsaid, uint64_t(0));
        CHECK_EQ(read + c.lost, uint64_t(c.made));
        CHECK_EQ(before, int64_t(c.made) - 1);
    }
}

TEST_MAIN_BEGIN
RUN(in_order);
RUN(full);
RUN(two_threads);
TEST_MAIN_END
