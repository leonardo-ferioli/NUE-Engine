// The time a transfer takes (holly/flow.hpp), alone: how much has moved at a moment, and when it is over, against sums made by hand. The bytes themselves are only counted here.
#include "holly_support.hpp"

#include "holly/flow.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using system::holly::Flow;

namespace {

constexpr uint32_t kPiece = 0x1000;

struct Counted {
    explicit Counted(uint32_t piece = kPiece) : flow(bus, piece, [this](uint32_t at, uint32_t bytes) { return move(at, bytes); }, [this] { ended.push_back(bus.now()); }) {}
    TestBus bus;
    uint32_t sum = 0, largest = 0, ready = 0xFFFFFFFF;             // `ready`: bytes that the source has
    bool in_order = true, more_at_once = false;
    std::vector<uint64_t> ended;
    Flow flow;

    uint32_t move(uint32_t at, uint32_t bytes) {
        in_order = in_order && at == sum;
        largest = std::max(largest, bytes);
        const uint32_t given = std::min(bytes, ready);
        ready -= given;
        sum += given;
        if (given < bytes && more_at_once) {
            more_at_once = false;
            ready = 0xFFFFFFFF;
            flow.go_on();
        }
        return given;
    }
};

}  // namespace

TEST_CASE(as_much_as_there_was_time_for) {
    Counted c;
    c.flow.start(100000, 200000000);                               // a cycle for each byte
    CHECK(c.flow.busy());
    CHECK_EQ(c.flow.moved(), 0u);
    c.bus.advance(1000);
    CHECK_EQ(c.sum, 0u);                                           // nobody has looked, and it is not time for a piece
    CHECK_EQ(c.flow.moved(), 992u);                                // whole steps of 32
    CHECK_EQ(c.sum, 992u);
    c.bus.advance(9000);
    CHECK_EQ(c.flow.moved(), 9984u);
    c.bus.advance(89999);
    CHECK(c.ended.empty());
    CHECK_EQ(c.flow.moved(), 99968u);
    c.bus.advance(1);
    CHECK_EQ(c.ended.size(), size_t(1));
    CHECK_EQ(c.ended[0], uint64_t(100000));
    CHECK(!c.flow.busy());
    CHECK_EQ(c.flow.moved(), 100000u);
    CHECK_EQ(c.sum, 100000u);
    CHECK_EQ(c.largest, kPiece);
    CHECK(c.in_order);
}

TEST_CASE(rates) {
    struct Row { uint32_t bytes; uint64_t rate, cycles; };
    static constexpr Row rows[] = {{4096, 25000000, 32768}, {1000, 30000000, 6667}, {32, 800000000, 8}, {0x02000000, 11300000, 593883753}, {8192, 0, 2}, {100, 3, 6666666667}};
    for (const Row& row : rows) {
        Counted c;
        c.flow.start(row.bytes, row.rate);
        CHECK_EQ(c.sum, 0u);
        c.bus.advance(row.cycles + 10);
        CHECK_EQ(c.sum, row.bytes);
        CHECK_EQ(c.ended.size(), size_t(1));
        if (row.rate) CHECK_EQ(c.ended[0], row.cycles);
        else CHECK(c.ended[0] <= row.cycles);                      // at once
    }
}

// Time in one step, or in many small ones with somebody who looks all the time: the same.
TEST_CASE(looking_changes_nothing) {
    Counted all, looked;
    all.flow.start(50000, 170000000);
    looked.flow.start(50000, 170000000);
    all.bus.advance(100000);
    for (int i = 0; i < 100000 / 7 + 1; ++i) {
        looked.bus.advance(7);
        looked.flow.moved();
    }
    CHECK_EQ(all.sum, 50000u);
    CHECK_EQ(looked.sum, 50000u);
    CHECK(all.ended == looked.ended);
    CHECK_EQ(all.ended[0], uint64_t(58824));                       // 50000 * 200 / 170, rounded up
}

TEST_CASE(a_pause) {
    Counted c;
    c.flow.start(100000, 200000000);
    c.bus.advance(1000);
    c.flow.pause();
    CHECK(c.flow.held());
    CHECK_EQ(c.sum, 992u);
    c.bus.advance(5000);
    CHECK_EQ(c.flow.moved(), 992u);
    c.flow.pause();                                                // twice is once
    c.flow.go_on();
    CHECK(!c.flow.held());
    c.bus.advance(100);
    CHECK_EQ(c.flow.moved(), 992u + 96u);
    c.bus.advance(200000);
    CHECK_EQ(c.sum, 100000u);
    CHECK_EQ(c.ended.size(), size_t(1));
    CHECK_EQ(c.ended[0], uint64_t(6000 + 100000 - 992));
    CHECK(c.in_order);
}

TEST_CASE(a_source_that_has_less) {
    Counted c;
    c.ready = 5000;
    c.flow.start(20000, 200000000);
    c.bus.advance(100000);
    CHECK_EQ(c.sum, 5000u);
    CHECK(c.flow.busy());
    CHECK(c.ended.empty());
    c.ready = 0;
    c.flow.go_on();                                                // it said that it had more, and had not
    c.bus.advance(100000);
    CHECK_EQ(c.sum, 5000u);
    CHECK(c.flow.busy());
    c.ready = 100000;
    c.flow.go_on();
    c.bus.advance(15000);
    CHECK_EQ(c.sum, 20000u);
    CHECK_EQ(c.ended.size(), size_t(1));
    CHECK_EQ(c.ended[0], uint64_t(215000));
    CHECK(c.in_order);
}

// The source gets more, and says so, while it is being asked: the word must not be lost.
TEST_CASE(more_in_the_middle_of_a_move) {
    Counted c;
    c.ready = 5000;
    c.more_at_once = true;
    c.flow.start(20000, 200000000);
    c.bus.advance(30000);
    CHECK_EQ(c.sum, 20000u);
    CHECK_EQ(c.ended.size(), size_t(1));
    CHECK(c.in_order);
}

TEST_CASE(stopped) {
    Counted c;
    c.flow.start(100000, 200000000);
    c.bus.advance(1000);
    c.flow.stop();
    CHECK(!c.flow.busy());
    CHECK_EQ(c.sum, 992u);                                         // what was due is there
    c.bus.advance(200000);
    CHECK_EQ(c.sum, 992u);
    CHECK_EQ(c.flow.moved(), 992u);
    CHECK(c.ended.empty());
    c.sum = 0;
    c.flow.start(64, 200000000);                                   // and it can be used again
    c.bus.advance(64);
    CHECK_EQ(c.sum, 64u);
    CHECK_EQ(c.ended.size(), size_t(1));
    CHECK_EQ(c.ended[0], uint64_t(201064));
}

TEST_MAIN_BEGIN
RUN(as_much_as_there_was_time_for);
RUN(rates);
RUN(looking_changes_nothing);
RUN(a_pause);
RUN(a_source_that_has_less);
RUN(more_in_the_middle_of_a_move);
RUN(stopped);
TEST_MAIN_END
