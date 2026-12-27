// 64-bit integers and lists that are changed in one piece.
#include "test_core.hpp"
#include "ex/lists.hpp"

using namespace core_test;

static uint64_t load(Console& c, uint32_t at) { uint64_t v; std::memcpy(&v, &c.byte(at), 8); return v; }
static void store(Console& c, uint32_t at, uint64_t v) { std::memcpy(&c.byte(at), &v, 8); }

TEST_CASE(integers) {
    Console c;
    const uint32_t a = c.memory(32) + 4, b = a + 8, d = b + 8;                  // on 4 bytes, not on 8
    store(c, a, 0xFFFFFFFFull);
    c.call("ExInterlockedAddLargeInteger", {a, 2, 1, 0});                       // 0x1'00000002
    CHECK_EQ(c.wide(), 0xFFFFFFFFull);
    CHECK_EQ(load(c, a), 0x2'0000'0001ull);
    c.call("ExInterlockedAddLargeInteger", {a, 0xFFFFFFFF, 0xFFFFFFFF, 0});     // minus one
    CHECK_EQ(c.wide(), 0x2'0000'0001ull);
    CHECK_EQ(load(c, a), 0x2'0000'0000ull);
    store(c, a, 0x7FFFFFFFFFFFFFFFull);
    c.call("ExInterlockedAddLargeInteger", {a, 1, 0, 0});                       // goes round
    CHECK_EQ(load(c, a), 0x8000000000000000ull);

    store(c, a, 0xFFFFFFFFull);
    c.call("ExInterlockedAddLargeStatistic", {a, 0x80000001});                  // without a sign
    CHECK_EQ(load(c, a), 0x1'8000'0000ull);

    store(c, a, 5);
    store(c, b, 0x1234567890ull);
    store(c, d, 6);
    c.call("ExInterlockedCompareExchange64", {a, b, d});
    CHECK(c.wide() == 5 && load(c, a) == 5);
    store(c, d, 5);
    c.call("ExInterlockedCompareExchange64", {a, b, d});
    CHECK(c.wide() == 5 && load(c, a) == 0x1234567890ull && load(c, b) == 0x1234567890ull && load(c, d) == 5);
}

static std::string order(Console& c, uint32_t head, uint32_t first) {           // letters by address, in both directions
    std::string forwards, backwards;
    for (uint32_t e = c.k.ptr<ListEntry>(head)->Flink; e != head; e = c.k.ptr<ListEntry>(e)->Flink) forwards += char('a' + (e - first) / 8);
    for (uint32_t e = c.k.ptr<ListEntry>(head)->Blink; e != head; e = c.k.ptr<ListEntry>(e)->Blink) backwards.insert(backwards.begin(), char('a' + (e - first) / 8));
    CHECK(forwards == backwards);
    return forwards;
}
TEST_CASE(lists) {
    Console c;
    const uint32_t head = c.memory(8), a = c.memory(4 * 8), b = a + 8, d = b + 8, e = d + 8;
    make_empty(c.k, head);
    CHECK_EQ(c.call("ExfInterlockedRemoveHeadList", {head}), 0u);
    CHECK_EQ(c.call("ExfInterlockedInsertHeadList", {head, a}), 0u);
    CHECK_EQ(c.call("ExfInterlockedInsertHeadList", {head, b}), a);
    CHECK_EQ(c.call("ExfInterlockedInsertTailList", {head, d}), a);
    CHECK_EQ(c.call("ExfInterlockedInsertTailList", {head, e}), d);
    CHECK(order(c, head, a) == "bacd");
    CHECK_EQ(c.call("ExfInterlockedRemoveHeadList", {head}), b);
    CHECK_EQ(c.call("ExfInterlockedRemoveHeadList", {head}), a);
    CHECK(order(c, head, a) == "cd");
    CHECK_EQ(c.call("ExfInterlockedRemoveHeadList", {head}), d);
    CHECK_EQ(c.call("ExfInterlockedRemoveHeadList", {head}), e);
    CHECK_EQ(c.call("ExfInterlockedRemoveHeadList", {head}), 0u);
    CHECK(is_empty(c.k, head));
    CHECK_EQ(c.call("ExfInterlockedInsertTailList", {head, a}), 0u);
}

TEST_CASE(stacks) {
    Console c;
    const uint32_t head = c.memory(8), a = c.memory(4), b = c.memory(4), d = c.memory(4);
    const auto depth = [&] { return *c.k.ptr<uint16_t>(head + 4); };
    const auto sequence = [&] { return *c.k.ptr<uint16_t>(head + 6); };
    CHECK_EQ(c.call("InterlockedPopEntrySList", {head}), 0u);
    CHECK_EQ(c.call("InterlockedFlushSList", {head}), 0u);
    CHECK(depth() == 0 && sequence() == 0);
    CHECK_EQ(c.call("InterlockedPushEntrySList", {head, a}), 0u);
    CHECK_EQ(c.call("InterlockedPushEntrySList", {head, b}), a);
    CHECK_EQ(c.call("InterlockedPushEntrySList", {head, d}), b);
    CHECK(depth() == 3 && sequence() == 3);
    CHECK_EQ(c.call("InterlockedPopEntrySList", {head}), d);
    CHECK(depth() == 2 && sequence() == 3 && c.word(head) == b);
    CHECK_EQ(c.call("InterlockedPushEntrySList", {head, d}), b);
    CHECK_EQ(c.call("InterlockedFlushSList", {head}), d);
    CHECK(depth() == 0 && sequence() == 4 && c.word(head) == 0);
    CHECK(c.word(d) == b && c.word(b) == a && c.word(a) == 0);                  // the chain is whoever flushed it
}

// The same through the second view of RAM, where pushbuffers and other shared memory lie.
TEST_CASE(second_view) {
    Console c;
    const uint32_t page = c.bridge.memory().allocate_contiguous(4096), other = page - kRamBegin + kWriteCombined;
    c.call("ExInterlockedAddLargeStatistic", {other, 7});
    CHECK_EQ(load(c, page), 7ull);
    CHECK_EQ(c.call("InterlockedPushEntrySList", {other + 16, other + 32}), 0u);
    CHECK_EQ(c.word(page + 16), other + 32);
}

TEST_MAIN_BEGIN
    RUN(integers);
    RUN(lists);
    RUN(stacks);
    RUN(second_view);
TEST_MAIN_END
