// The first program on a machine whose mailboxes block, as the console's do: the SPU has a thread of its own, and this one is the PPU.
#include "first/both_ways.hpp"
#include "guest.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
std::vector<uint8_t> program;

// One box of four words to the SPU and one of one word back.
class Mailboxes {
public:
    explicit Mailboxes(Side& side) : side_(side) {
        side.console.answer = [this](SPUContext& ctx, uint32_t channel) { return channel == RdInMbox ? take(ctx) : 0; };
        side.console.take = [this](SPUContext&, uint32_t channel, uint32_t value) { if (channel == WrOutMbox) give(value); };
    }
    void send(uint32_t value) {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [&] { return in_.size() < 4; });
        in_.push_back(value);
        changed_.notify_all();
    }
    uint32_t receive() {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [&] { return !out_.empty(); });
        const uint32_t v = out_.front();
        out_.pop_front();
        changed_.notify_all();
        return v;
    }
    void wait_until_it_waits() { std::unique_lock lock(mutex_); changed_.wait(lock, [&] { return waits_ && in_.empty(); }); }
    void end() {                                        // the thread group is terminated while the SPU stands at its mailbox
        const std::lock_guard lock(mutex_);
        ended_ = true;
        __atomic_store_n(&side_.ctx.leave, uint32_t(kEnded), __ATOMIC_RELEASE);
        changed_.notify_all();
    }

private:
    uint32_t take(SPUContext& ctx) {
        std::unique_lock lock(mutex_);
        waits_ = true;
        changed_.notify_all();
        changed_.wait(lock, [&] { return !in_.empty() || ended_; });
        waits_ = false;
        if (ended_) return ctx.leave = kEnded, 0;
        const uint32_t v = in_.front();
        in_.pop_front();
        changed_.notify_all();
        return v;
    }
    void give(uint32_t value) {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [&] { return out_.empty() || ended_; });
        out_.push_back(value);
        changed_.notify_all();
    }

    Side& side_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<uint32_t> in_, out_;
    bool waits_ = false, ended_ = false;
};

TEST_CASE(sums_what_the_mailbox_brings) {
    auto a = std::make_unique<Side>(true, program), b = std::make_unique<Side>(false, program);
    for (Side* side : {a.get(), b.get()}) {
        Mailboxes boxes(*side);
        std::thread spu([side] { side->go(); });
        uint32_t sum = 0;
        boxes.send(1000);
        for (uint32_t n = 0; n < 1000; ++n) boxes.send(n * n + 0x01000000), sum += n * n + 0x01000000;
        CHECK_EQ(boxes.receive(), sum);
        spu.join();
        CHECK_EQ(side->ctx.leave, uint32_t(kStopped));
        CHECK_EQ(side->ctx.pc, 0x128u);
        CHECK_EQ(side->memory(0x140), sum);
        CHECK_EQ(side->console.asked.back().what, 's');
        CHECK_EQ(side->console.asked.back().number, 0x102u);
        side->console.answer = nullptr, side->console.take = nullptr;
    }
    CHECK(same(*a, *b, "sum"));
}

TEST_CASE(ends_while_it_waits) {
    for (const bool translated : {true, false}) {
        const auto side = std::make_unique<Side>(translated, program);
        Mailboxes boxes(*side);
        std::thread spu([&] { side->go(); });
        boxes.send(3), boxes.send(7);
        boxes.wait_until_it_waits();
        boxes.end();
        spu.join();
        CHECK_EQ(side->ctx.leave, uint32_t(kEnded));
        CHECK_EQ(side->ctx.pc, 0x110u);                 // behind the rdch in the loop
    }
}

TEST_CASE(is_what_was_written) {
    CHECK_STR(guest_image.name, "guest");
    CHECK_EQ(guest_image.version, kSpuCodeVersion);
    CHECK_EQ(guest_image.address, 0x100u);
    CHECK_EQ(guest_image.size, 0x28u);                  // to behind the stop: the sum is not part of it
    CHECK(guest_image.bytes != nullptr);
    CHECK_EQ(code_hash({guest_image.bytes, guest_image.size}), guest_image.hash);
    uint32_t base = 1;
    const auto side = std::make_unique<Side>(true, program);
    CHECK(find_image(side->ls, 0x100, &base) == &guest_image);
    CHECK_EQ(base, 0u);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    program = read_file(std::string(argv[1]) + "/guest.elf");
    add_image(guest_image);
    RUN(is_what_was_written);
    RUN(sums_what_the_mailbox_brings);
    CHECK_EQ(missed_sum(), 0ull);
    say_missed();
    RUN(ends_while_it_waits);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
