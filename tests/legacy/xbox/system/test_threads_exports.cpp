// That the 104 exports of ke/ and ps/ are all there, and the ones that are a single step.
#include "test_core.hpp"

using namespace core_test;

TEST_CASE(all_there) {
    static constexpr uint32_t kOurs[] = {
        51, 52, 53, 54, 55, 79, 92, 93, 94, 97, 98, 99, 100, 101, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 121, 122, 123, 124, 125, 126, 127, 128, 129,
        130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 155, 158, 159, 160, 161, 163,
        185, 186, 189, 191, 192, 193, 194, 205, 206, 209, 212, 213, 214, 216, 221, 222, 223, 224, 225, 227, 228, 229, 230, 231, 232, 233, 234, 235, 238,
        254, 255, 256, 257, 258,
    };
    CHECK_EQ(std::size(kOurs), size_t(104));
    Console c;
    for (const uint32_t ordinal : kOurs) {
        const bool there = c.bridge.exports().provided(ordinal);
        if (!there) std::printf("  missing: %s\n", std::string(loader::find_export(ordinal)->name).c_str());
        CHECK(there);
    }
}

TEST_CASE(interlocked) {
    Console c;
    const uint32_t v = c.memory(4);
    c.word(v) = 0xFFFFFFFF;
    CHECK(c.call("InterlockedIncrement", {v}) == 0 && c.call("InterlockedIncrement", {v}) == 1 && c.call("InterlockedDecrement", {v}) == 0 && c.word(v) == 0);
    CHECK(c.call("InterlockedExchange", {v, 7}) == 0 && c.word(v) == 7);
    CHECK(c.call("InterlockedExchangeAdd", {v, 5}) == 7 && c.word(v) == 12);
    // destination, new value, what it has to be
    CHECK(c.call("InterlockedCompareExchange", {v, 1, 2}) == 12 && c.word(v) == 12);
    CHECK(c.call("InterlockedCompareExchange", {v, 1, 12}) == 12 && c.word(v) == 1);
}

// The headers that a title may look at.
TEST_CASE(objects_by_address) {
    Console c;
    const uint32_t at = c.memory(sizeof(KQueue));
    const auto header = [&](uint8_t type, uint8_t words, int32_t state) {
        const DispatcherHeader& h = *c.k.ptr<DispatcherHeader>(at);
        return h.Type == type && h.Size == words && h.SignalState == state && h.WaitListHead.Flink == at + 8 && h.WaitListHead.Blink == at + 8;
    };
    c.call("KeInitializeEvent", {at, 1, 1});
    CHECK(header(1, 4, 1));
    c.call("KeInitializeSemaphore", {at, 2, 9});
    CHECK(header(5, 5, 2) && c.word(at + 16) == 9);
    c.call("KeInitializeMutant", {at, 0});
    CHECK(header(2, 8, 1) && c.word(at + 24) == 0);
    c.call("KeInitializeTimerEx", {at, 1});
    CHECK(header(9, 10, 0));
    c.call("KeInitializeQueue", {at, 3});
    CHECK(header(4, 10, 0) && c.word(at + 28) == 3 && c.word(at + 16) == at + 16 && c.word(at + 32) == at + 32);
}

TEST_MAIN_BEGIN
    RUN(all_there);
    RUN(interlocked);
    RUN(objects_by_address);
TEST_MAIN_END
