// The system's own echo, to this machine. Skipped where it lets no program ask.
#include "loopback.hpp"
#include "ping/echo.hpp"

#include <atomic>
#include <thread>
#include <vector>

using namespace loopback;

static bool right(size_t size, uint8_t start) {
    std::vector<uint8_t> data(size);
    for (size_t i = 0; i < size; ++i) data[i] = uint8_t(start + i * 7);
    const Echo r = host::echo(Address::ipv4(kHere), data, uint32_t(kLong), 64);
    if (r.error == Error::None && r.data == data && r.from == Address::ipv4(kHere) && r.milliseconds < uint32_t(kLong)) return true;
    std::printf("  %zu bytes: %s, %zu came back after %u ms\n", size, name(r.error), r.data.size(), r.milliseconds);
    return false;
}

TEST_CASE(sizes) {
    for (const size_t size : {0, 1, 2, 31, 56, 1400, 8000}) CHECK(right(size, uint8_t(size)));
}

TEST_CASE(together) {                                       // everyone gets the answer to its own question
    std::atomic<int> wrong{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) threads.emplace_back([&wrong, t] { for (int i = 0; i < 20; ++i) if (!right(40, uint8_t(t * 32 + i))) ++wrong; });
    for (std::thread& t : threads) t.join();
    CHECK_EQ(wrong.load(), 0);
}

TEST_MAIN_BEGIN
    if (!loopback::there()) return 77;
    if (const Error e = host::echo(Address::ipv4(kHere), {}, uint32_t(kLong), 64).error; e == Error::Access || e == Error::TimedOut || e == Error::Protocol || e == Error::NotSupported) {
        std::printf("skipped: no echo from this system (%s)\n", name(e));
        return 77;
    }
    RUN(sizes);
    RUN(together);
TEST_MAIN_END
