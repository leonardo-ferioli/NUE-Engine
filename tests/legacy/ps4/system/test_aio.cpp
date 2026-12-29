// What makes a title wait: asynchronous reads and writes, descriptors that belong to another part of the console (sockets), poll and select over them, and
// flock. The order in which things happen is not left to the clock: a file of the test's own holds a read back until the test lets it go on.
#include "nue_test.h"
#include "support/guest.hpp"

#include "files/descriptors.hpp"
#include "files/types.hpp"
#include "nue_legacy/ps4/system/system.hpp"

#include "nue/core.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace nue::legacy::ps4;
using namespace nue::legacy::ps4::system::files;                        // the numbers and the structures
namespace fs = std::filesystem;

namespace {

template <class R = int32_t, class... A> R k(const char* name, A... arguments) { return guest::import<R>("libkernel", name, arguments...); }
template <class R = int32_t, class... A> R p(const char* name, A... arguments) { return guest::import<R>("libScePosix", name, arguments...); }
template <class... A> bool fails(int32_t error, const char* name, A... arguments) {                                   // sceKernel...: a kernel error
    const int32_t got = k(name, arguments...);
    if (got != kernel_error(error)) std::printf("  %s answers %08x, not %08x\n", name, unsigned(got), unsigned(kernel_error(error)));
    return got == kernel_error(error);
}
template <class... A> bool posix_fails(int32_t error, const char* name, A... arguments) {                             // -1 and errno
    services().set_errno(0);
    const int32_t got = p(name, arguments...);
    if (got != -1 || services().get_errno() != error) std::printf("  %s answers %d with errno %d, not %d\n", name, got, services().get_errno(), error);
    return got == -1 && services().get_errno() == error;
}

uint32_t* const kNoLimit = nullptr;                                      // microseconds
fs::path g_folder;
std::string utf8(const fs::path& path) { const std::u8string s = path.generic_u8string(); return {s.begin(), s.end()}; }
std::string host_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
int32_t opened(const char* path, int32_t flags = kReadOnly) {
    const int32_t d = k("sceKernelOpen", path, flags, 0777);
    if (d < 0) std::printf("  sceKernelOpen %s with %x answers %08x\n", path, unsigned(flags), unsigned(d));
    CHECK(d >= 3);
    return d;
}
void closed(int32_t d) { CHECK_EQ(k("sceKernelClose", d), 0); }

// ---------------------------------------------------------------------------------------------------- asynchronous requests

// A file whose reads wait until they are let through one by one. What was asked of it, and in which order, is told by the offsets.
class Gate final : public File {
public:
    Gate() : File(kReadWrite, "/gate") {}
    int64_t read(const Iovec* pieces, int32_t count, int64_t offset) override {
        pass(offset);
        std::memset(pieces[0].base, int(offset & 0xFF), size_t(pieces[0].bytes));
        return bytes_of(pieces, count);
    }
    int64_t write(const Iovec* pieces, int32_t count, int64_t offset) override { pass(offset); return bytes_of(pieces, count); }
    int64_t stat(Stat& out) override { out = Stat{}; return 0; }

    void let(int more) { std::lock_guard lock(mutex_); allowed_ += more; changed_.notify_all(); }
    std::vector<int64_t> begun() { std::lock_guard lock(mutex_); return begun_; }
    void until_begun(size_t n) { std::unique_lock lock(mutex_); changed_.wait(lock, [&] { return begun_.size() >= n; }); }
    void forget() { std::lock_guard lock(mutex_); begun_.clear(); allowed_ = 0; }

private:
    void pass(int64_t offset) {
        std::unique_lock lock(mutex_);
        begun_.push_back(offset);
        changed_.notify_all();
        changed_.wait(lock, [&] { return allowed_ > 0; });
        --allowed_;
    }
    std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<int64_t> begun_;
    int allowed_ = 0;
};
std::shared_ptr<Gate> g_gate;
int32_t g_gate_number = -1;

uint32_t state_of(const AioResult& r) { return __atomic_load_n(&r.state, __ATOMIC_ACQUIRE); }
uint32_t polled(int32_t id) {
    uint32_t state = 99;
    CHECK_EQ(k("sceKernelAioPollRequest", id, &state), 0);
    return state;
}
void deleted(int32_t id) {
    int32_t result = 99;
    CHECK(k("sceKernelAioDeleteRequest", id, &result) == 0 && result == 0);
}
// One read of 16 bytes at an offset.
struct Read {
    uint8_t bytes[16];
    AioResult result{77, 77, 0};
    int32_t id = 0;
    Read() { std::memset(bytes, 0xEE, sizeof bytes); }
    AioCommand command(int64_t offset, int32_t descriptor) { return {offset, sizeof bytes, bytes, &result, descriptor, 0}; }
    void submit(int64_t offset, int32_t priority = 0, int32_t descriptor = g_gate_number) {
        AioCommand c = command(offset, descriptor);
        CHECK(k("sceKernelAioSubmitReadCommands", &c, 1, priority, &id) == 0 && id != 0);
    }
    bool all(int value) const { return std::count(bytes, bytes + sizeof bytes, uint8_t(value)) == int64_t(sizeof bytes); }
    bool done(int value) const { return state_of(result) == kAioCompleted && result.value == 16 && all(value); }
    bool aborted() const { return state_of(result) == kAioAborted && result.value == kernel_error(kECANCELED) && all(0xEE); }
    bool waiting() const { return state_of(result) == kAioSubmitted && result.value == 0 && all(0xEE); }
};

}  // namespace

TEST_CASE(in_order_of_priority) {                                        // one thread works: see main
    g_gate->forget();
    CHECK(k("sceKernelAioInitializeImpl", uint64_t(0), 0) == 0);
    Read a, b, c, d, e, f, g;
    a.submit(1);
    g_gate->until_begun(1);
    CHECK(polled(a.id) == kAioProcessing && state_of(a.result) == kAioProcessing);
    b.submit(2);
    c.submit(3, 10);
    AioCommand two[] = {d.command(4, g_gate_number), e.command(5, g_gate_number)};
    CHECK_EQ(k("sceKernelAioSubmitReadCommands", two, 2, 10, &d.id), 0);  // one request of two commands
    f.submit(6, -5);
    g.submit(7);
    std::vector<int32_t> ids{a.id, b.id, c.id, d.id, f.id, g.id};
    CHECK_EQ(std::set<int32_t>(ids.begin(), ids.end()).size(), 6u);
    std::vector<uint32_t> states(6, 99);
    CHECK(k("sceKernelAioPollRequests", ids.data(), 6, states.data()) == 0 && (states == std::vector<uint32_t>{2, 1, 1, 1, 1, 1}));
    CHECK(b.waiting() && c.waiting() && d.waiting() && e.waiting() && f.waiting());
    g_gate->let(100);
    CHECK_EQ(k("sceKernelAioWaitRequests", ids.data(), 6, states.data(), kAioWaitAll, kNoLimit), 0);
    CHECK((g_gate->begun() == std::vector<int64_t>{1, 3, 4, 5, 2, 7, 6}));
    CHECK(std::count(states.begin(), states.end(), uint32_t(kAioCompleted)) == 6 && polled(f.id) == kAioCompleted);
    CHECK(a.done(1) && b.done(2) && c.done(3) && d.done(4) && e.done(5) && f.done(6) && g.done(7));

    std::vector<int32_t> results(6, 99);
    CHECK(k("sceKernelAioDeleteRequests", ids.data(), 6, results.data()) == 0 && std::count(results.begin(), results.end(), 0) == 6);
    ids[1] = a.id;
    CHECK(fails(kEINVAL, "sceKernelAioPollRequest", a.id, states.data()) && states[0] == 0);
    CHECK(fails(kEINVAL, "sceKernelAioDeleteRequests", ids.data(), 2, results.data()) && results[1] == kernel_error(kEINVAL));
    CHECK(fails(kEINVAL, "sceKernelAioWaitRequest", a.id, states.data(), kNoLimit) && fails(kEINVAL, "sceKernelAioPollRequest", 0, states.data()));
}

TEST_CASE(cancelled) {
    g_gate->forget();
    Read a, b, c, d, e, f;
    AioCommand two[] = {a.command(1, g_gate_number), b.command(2, g_gate_number)};
    int32_t first = 0;
    CHECK_EQ(k("sceKernelAioSubmitReadCommands", two, 2, 0, &first), 0);
    g_gate->until_begun(1);
    c.submit(3);
    d.submit(4);
    AioCommand more[] = {e.command(5, g_gate_number), f.command(6, g_gate_number)};
    int32_t each[2] = {};
    CHECK(k("sceKernelAioSubmitReadCommandsMultiple", more, 2, 0, each) == 0 && each[0] != each[1]);

    uint32_t state = 99;                                                 // nobody has begun it: it never happens
    CHECK(k("sceKernelAioCancelRequest", c.id, &state) == 0 && state == kAioAborted && c.aborted() && polled(c.id) == kAioAborted);
    const int32_t some[] = {each[1], 12345678, c.id};
    uint32_t states[3] = {99, 99, 99};
    CHECK(fails(kEINVAL, "sceKernelAioCancelRequests", some, 3, states) && states[0] == kAioAborted && states[1] == 0 && states[2] == kAioAborted);
    CHECK(f.aborted());
    // The first of its two is being read, and is finished; the second is not begun.
    CHECK(k("sceKernelAioCancelRequest", first, &state) == 0 && state == kAioProcessing);
    CHECK(state_of(a.result) == kAioProcessing && b.aborted() && polled(first) == kAioProcessing);
    g_gate->let(100);
    CHECK(k("sceKernelAioWaitRequest", first, &state, kNoLimit) == 0 && state == kAioAborted && a.done(1) && b.aborted());
    const int32_t rest[] = {d.id, each[0]};
    CHECK(k("sceKernelAioWaitRequests", rest, 2, states, kAioWaitAll, kNoLimit) == 0 && d.done(4) && e.done(5));
    CHECK((g_gate->begun() == std::vector<int64_t>{1, 4, 5}));
    CHECK(k("sceKernelAioCancelRequest", d.id, &state) == 0 && state == kAioCompleted && d.done(4));                  // too late
    for (const int32_t id : {first, c.id, d.id, each[0], each[1]}) deleted(id);
}

TEST_CASE(waiting_for_requests) {
    g_gate->forget();
    Read a, b, c;
    a.submit(1);
    g_gate->until_begun(1);
    b.submit(2);
    c.submit(3);
    const int32_t ids[] = {a.id, b.id, c.id};
    uint32_t states[3] = {99, 99, 99}, left = 20'000;
    const int64_t start = nue_time_ns();
    CHECK(fails(kETIMEDOUT, "sceKernelAioWaitRequest", a.id, states, &left) && left == 0 && states[0] == kAioProcessing);
    CHECK(nue_time_ns() - start >= 20'000'000);
    left = 0;
    CHECK(fails(kETIMEDOUT, "sceKernelAioWaitRequests", ids, 3, states, kAioWaitAny, &left) && states[1] == kAioSubmitted && states[2] == kAioSubmitted);
    CHECK_EQ(k("sceKernelAioCancelRequest", b.id, states), 0);
    left = 30'000'000;                                                   // of any: one has ended already
    CHECK(k("sceKernelAioWaitRequests", ids, 3, states, kAioWaitAny, &left) == 0 && states[0] == kAioProcessing && states[1] == kAioAborted);
    CHECK(states[2] == kAioSubmitted && left > 0 && left <= 30'000'000);

    std::atomic<int> answered{0};
    std::vector<std::thread> threads;                                    // several wait for the same ones
    for (int i = 0; i < 4; ++i) threads.emplace_back([&, i] {
        uint32_t mine[3] = {};
        const int32_t error = k("sceKernelAioWaitRequests", ids, 3, mine, i % 2 ? kAioWaitAll : kAioWaitAny, kNoLimit);
        if (!error && (i % 2 == 0 || (mine[0] == kAioCompleted && mine[1] == kAioAborted && mine[2] == kAioCompleted))) ++answered;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    g_gate->let(1);
    g_gate->until_begun(2);
    CHECK(polled(a.id) == kAioCompleted && a.done(1) && polled(c.id) == kAioProcessing);
    g_gate->let(1);
    for (std::thread& t : threads) t.join();
    CHECK(answered == 4 && c.done(3));
    for (const int32_t id : ids) deleted(id);

    Read d;
    d.submit(4);
    g_gate->until_begun(3);
    deleted(d.id);                                                       // nobody has its id any more, and it is finished all the same
    CHECK(fails(kEINVAL, "sceKernelAioPollRequest", d.id, states));
    g_gate->let(1);
    while (state_of(d.result) != kAioCompleted) std::this_thread::yield();
    CHECK(d.done(4));

    CHECK(fails(kEINVAL, "sceKernelAioWaitRequests", ids, 1, states, 3u, &left));
    CHECK(fails(kEINVAL, "sceKernelAioWaitRequests", ids, 0, states, kAioWaitAll, &left));
    CHECK(fails(kEINVAL, "sceKernelAioPollRequests", ids, 129, states) && fails(kEFAULT, "sceKernelAioPollRequests", ids, 1, uint64_t(0)));
    CHECK(fails(kEFAULT, "sceKernelAioCancelRequests", uint64_t(0), 1, states) && fails(kEFAULT, "sceKernelAioDeleteRequest", a.id, uint64_t(0)));
}

TEST_CASE(real_files) {
    const int32_t d = opened("/data/a.bin", kReadWrite | kCreate);
    char hello[] = "hello", world[] = "world";
    AioResult written[3]{};
    AioCommand writes[] = {{0, 5, hello, &written[0], d, 0}, {5, 5, world, &written[1], d, 0}, {10, 1, hello + 4, &written[2], d, 0}};
    int32_t ids[8] = {};
    uint32_t states[8] = {};
    CHECK(k("sceKernelAioSubmitWriteCommands", writes, 2, 0, ids) == 0 && k("sceKernelAioSubmitWriteCommandsMultiple", writes + 2, 1, 0, ids + 1) == 0);
    CHECK_EQ(k("sceKernelAioWaitRequests", ids, 2, states, kAioWaitAll, kNoLimit), 0);
    CHECK(written[0].value == 5 && written[1].value == 5 && written[2].value == 1 && host_text(g_folder / "data" / "a.bin") == "helloworldo");
    CHECK_EQ(k<int64_t>("sceKernelLseek", d, int64_t(0), kFromHere), 0); // the position is nobody's business
    deleted(ids[0]), deleted(ids[1]);

    const int32_t only_written = opened("/data/a.bin", kWriteOnly);
    Read good, last, nowhere, not_to_read, before, behind;
    char* const no_buffer = nullptr;
    AioResult bad_buffer{};
    AioCommand reads[] = {good.command(5, d), last.command(11, d), nowhere.command(0, 700), not_to_read.command(0, only_written), before.command(-1, d),
                          behind.command(int64_t(1) << 40, d), {0, 4, no_buffer, &bad_buffer, d, 0}};
    CHECK_EQ(k("sceKernelAioSubmitReadCommandsMultiple", reads, 7, 0, ids), 0);
    closed(d);                                                           // what has been asked for goes on
    CHECK_EQ(k("sceKernelAioWaitRequests", ids, 7, states, kAioWaitAll, kNoLimit), 0);
    CHECK_EQ(std::count(states, states + 7, uint32_t(kAioCompleted)), 7); // an error is a result like any other
    CHECK(good.result.value == 6 && !std::memcmp(good.bytes, "worldo", 6) && good.bytes[6] == 0xEE && last.result.value == 0 && behind.result.value == 0);
    CHECK(nowhere.result.value == kernel_error(kEBADF) && not_to_read.result.value == kernel_error(kEBADF) && before.result.value == kernel_error(kEINVAL));
    CHECK(bad_buffer.value == kernel_error(kEFAULT) && nowhere.all(0xEE));
    for (int i = 0; i < 7; ++i) deleted(ids[i]);

    AioCommand none = good.command(0, only_written);
    none.result = nullptr;
    CHECK(fails(kEFAULT, "sceKernelAioSubmitReadCommands", &none, 1, 0, ids) && fails(kEINVAL, "sceKernelAioSubmitReadCommands", reads, 0, 0, ids));
    CHECK(fails(kEFAULT, "sceKernelAioSubmitWriteCommands", uint64_t(0), 1, 0, ids));
    CHECK(fails(kEFAULT, "sceKernelAioSubmitWriteCommands", reads, 1, 0, uint64_t(0)));
    closed(only_written);
    CHECK_EQ(k("sceKernelUnlink", "/data/a.bin"), 0);
}

TEST_CASE(a_hundred_reads_and_some_cancelled) {
    // Now several threads work: what of the console's order is left is that nothing is lost, done twice, or done after it was cancelled.
    const_cast<SystemConfig&>(system_configuration()).io_threads = 4;
    constexpr size_t kReads = 100, kBytes = 4096;
    std::vector<uint32_t> words(kReads * kBytes / 4);
    for (size_t i = 0; i < words.size(); ++i) words[i] = uint32_t(i) * 2654435761u;
    const int32_t d = opened("/data/big.bin", kReadWrite | kCreate);
    CHECK_EQ(k<int64_t>("sceKernelWrite", d, words.data(), uint64_t(kReads * kBytes)), int64_t(kReads * kBytes));
    std::mt19937 random(20'150);
    size_t aborted = 0, completed = 0;
    for (int round = 0; round < 40; ++round) {
        std::vector<std::vector<uint8_t>> buffers(kReads, std::vector<uint8_t>(kBytes, 0xEE));
        std::vector<AioResult> results(kReads);
        std::vector<int32_t> ids(kReads);
        std::vector<uint32_t> states(kReads);
        std::vector<bool> cancelled(kReads);
        for (size_t i = 0; i < kReads; ++i) {
            AioCommand c{int64_t(i * kBytes), int64_t(kBytes), buffers[i].data(), &results[i], d, 0};
            CHECK_EQ(k("sceKernelAioSubmitReadCommands", &c, 1, int32_t(random() % 5), &ids[i]), 0);
            if (random() % 3) continue;
            const size_t which = random() % (i + 1);
            cancelled[which] = true;
            CHECK_EQ(k("sceKernelAioCancelRequest", ids[which], &states[which]), 0);
        }
        CHECK_EQ(k("sceKernelAioWaitRequests", ids.data(), int32_t(kReads), states.data(), kAioWaitAll, kNoLimit), 0);
        for (size_t i = 0; i < kReads; ++i) {
            const bool untouched = std::count(buffers[i].begin(), buffers[i].end(), uint8_t(0xEE)) == int64_t(kBytes);
            const bool right = !std::memcmp(buffers[i].data(), words.data() + i * kBytes / 4, kBytes);
            if (states[i] == kAioAborted) {
                ++aborted;
                CHECK(cancelled[i] && untouched && results[i].value == kernel_error(kECANCELED) && state_of(results[i]) == kAioAborted);
            } else {
                ++completed;
                CHECK(states[i] == kAioCompleted && right && results[i].value == int64_t(kBytes) && state_of(results[i]) == kAioCompleted);
            }
        }
        std::vector<int32_t> answers(kReads, 99);
        CHECK_EQ(k("sceKernelAioDeleteRequests", ids.data(), int32_t(kReads), answers.data()), 0);
    }
    std::printf("  %zu reads completed, %zu aborted\n", completed, aborted);
    CHECK(completed + aborted == 40 * kReads);

    // Several threads of the title at once, each with its own requests.
    std::atomic<int> wrong{0};
    std::vector<std::thread> threads;
    for (uint32_t t = 0; t < 6; ++t) threads.emplace_back([&, t] {
        std::mt19937 own(t);
        for (int i = 0; i < 100; ++i) {
            uint32_t got[4][64] = {}, states[4] = {};
            AioResult results[4]{};
            AioCommand commands[4];
            int32_t ids[4] = {}, answers[4] = {};
            size_t from[4];
            for (int n = 0; n < 4; ++n) {
                from[n] = own() % (words.size() - 64);
                commands[n] = {int64_t(from[n] * 4), 256, got[n], &results[n], d, 0};
            }
            if (k("sceKernelAioSubmitReadCommandsMultiple", commands, 4, int32_t(t), ids) != 0) ++wrong;
            uint32_t left = 60'000'000;
            if (k("sceKernelAioWaitRequests", ids, 4, states, kAioWaitAll, &left) != 0) ++wrong;
            for (int n = 0; n < 4; ++n) if (results[n].value != 256 || std::memcmp(got[n], words.data() + from[n], 256)) ++wrong;
            if (k("sceKernelAioDeleteRequests", ids, 4, answers) != 0) ++wrong;
        }
    });
    for (std::thread& t : threads) t.join();
    CHECK_EQ(wrong.load(), 0);
    closed(d);
    CHECK_EQ(k("sceKernelUnlink", "/data/big.bin"), 0);
}

// ---------------------------------------------------------------------------------------------------- descriptors of others, poll, select, flock

namespace {

// What another part of the console hands over: a box of bytes that a reader waits for.
struct Box {
    std::mutex mutex;
    std::condition_variable changed;
    std::string bytes;
    int32_t flags = kReadWrite;
    bool hung_up = false;
    int closed = 0, reads = 0;
    void add(const std::string& more) { std::lock_guard lock(mutex); bytes += more; changed.notify_all(); }
    Descriptor descriptor();
};
Box& box_of(void* object) { return *static_cast<Box*>(object); }
Descriptor Box::descriptor() {
    Descriptor d;
    d.object = this;
    d.read = [](void* object, void* to, uint64_t bytes) -> int64_t {
        Box& b = box_of(object);
        std::unique_lock lock(b.mutex);
        ++b.reads;
        if (b.bytes.empty() && (b.flags & kNonBlock)) return -kEAGAIN;
        b.changed.wait(lock, [&] { return !b.bytes.empty(); });
        const size_t n = std::min(size_t(bytes), b.bytes.size());
        std::memcpy(to, b.bytes.data(), n);
        b.bytes.erase(0, n);
        return int64_t(n);
    };
    d.write = [](void* object, const void* from, uint64_t bytes) -> int64_t {
        box_of(object).add(std::string(static_cast<const char*>(from), size_t(bytes)));
        return int64_t(bytes);
    };
    d.poll = [](void* object, int32_t wanted, int64_t timeout_us) -> int32_t {
        Box& b = box_of(object);
        std::unique_lock lock(b.mutex);
        const auto now = [&] { return (((b.bytes.empty() ? 0 : kPollIn) | kPollOut) & wanted) | (b.hung_up ? kPollHungUp : 0); };
        if (timeout_us < 0) b.changed.wait(lock, [&] { return now() != 0; });
        else b.changed.wait_for(lock, std::chrono::microseconds(timeout_us), [&] { return now() != 0; });
        return now();
    };
    d.control = [](void* object, int32_t command, int64_t argument) -> int32_t {
        Box& b = box_of(object);
        std::lock_guard lock(b.mutex);
        if (command == kSetFlags) b.flags = int32_t(argument);
        return command == kGetFlags ? b.flags : 0;
    };
    d.close = [](void* object) { ++box_of(object).closed; };
    return d;
}
int64_t microseconds_since(int64_t start_ns) { return (nue_time_ns() - start_ns) / 1000; }

}  // namespace

TEST_CASE(descriptors_of_others) {
    Box box;
    const int32_t d = services().add_descriptor(box.descriptor());
    CHECK_EQ(d, 3);
    char a[4] = {}, b[8] = {};
    const Iovec pieces[] = {{a, 3}, {b, 8}};
    CHECK(k<int64_t>("sceKernelWrite", d, "0123456", uint64_t(7)) == 7 && k<int64_t>("sceKernelRead", d, a, uint64_t(2)) == 2 && std::string(a) == "01");
    // One read, though it filled neither.
    CHECK(p<int64_t>("readv", d, pieces, 2) == 5 && std::string(a) == "234" && std::string(b) == "56" && box.reads == 2);
    CHECK(p<int64_t>("writev", d, pieces, 2) == 11 && box.bytes == std::string("23456\0\0\0\0\0\0", 11));
    box.bytes.clear();
    CHECK(fails(kESPIPE, "sceKernelLseek", d, int64_t(0), 0) && fails(kESPIPE, "sceKernelPread", d, a, uint64_t(1), int64_t(0)) &&
          fails(kEINVAL, "sceKernelFtruncate", d, int64_t(0)));
    Stat s{};
    CHECK(k("sceKernelFstat", d, &s) == 0 && (s.mode & kKindMask) == kSocketKind && p("isatty", d) == 0);
    CHECK(k("sceKernelFcntl", d, kGetFlags, int64_t(0)) == kReadWrite && k("sceKernelFcntl", d, kSetFlags, int64_t(kNonBlock)) == 0 &&
          box.flags == (kReadWrite | kNonBlock));
    CHECK(fails(kEAGAIN, "sceKernelRead", d, a, uint64_t(1)) && posix_fails(kEAGAIN, "read", d, a, uint64_t(1)));
    int32_t off = 0;
    CHECK(p("ioctl", d, uint64_t(kSetNonBlock), &off) == 0 && box.flags == kReadWrite);

    Descriptor found;
    CHECK(services().find_descriptor(d, found) && found.object == &box && !services().find_descriptor(1, found) && !services().find_descriptor(700, found));
    const int32_t twin = k("sceKernelDup", d);
    closed(d);
    CHECK(box.closed == 0 && !services().find_descriptor(d, found) && services().find_descriptor(twin, found));
    std::thread reader([&] { char c = 0; if (k<int64_t>("sceKernelRead", twin, &c, uint64_t(1)) != 1 || c != 'z') box.add("wrong"); });
    for (bool inside = false; !inside; std::this_thread::yield()) { std::lock_guard lock(box.mutex); inside = box.reads == 5; }
    closed(twin);
    CHECK_EQ(box.closed, 0);                                             // somebody is still inside it
    box.add("z");
    reader.join();
    CHECK(box.closed == 1 && box.bytes.empty() && fails(kEBADF, "sceKernelRead", twin, a, uint64_t(1)));

    const int32_t again = services().add_descriptor(box.descriptor());
    services().remove_descriptor(again);
    CHECK(box.closed == 1 && fails(kEBADF, "sceKernelClose", again));    // its owner took it out and closes it as it likes
    const int32_t file = opened("/app0/readme.txt");
    services().remove_descriptor(file);                                  // no object of anybody's
    closed(file);
}

TEST_CASE(waiting_for_several) {
    Box box, second;
    const int32_t file = opened("/app0/readme.txt"), d = services().add_descriptor(box.descriptor()), e = services().add_descriptor(second.descriptor());
    PollEntry entries[] = {{file, kPollIn | kPollOut | kPollInNormal, 99}, {-1, kPollIn, 99}, {d, kPollIn, 99}};
    CHECK(p("poll", entries, 3u, -1) == 1 && entries[0].happened == (kPollIn | kPollOut | kPollInNormal) && entries[1].happened == 0 &&
          entries[2].happened == 0);
    entries[1].descriptor = 700;
    CHECK(p("poll", entries, 3u, -1) == 2 && entries[1].happened == kPollInvalid && posix_fails(kEINVAL, "poll", entries, 2000u, 0));

    PollEntry one{d, kPollIn, 0};
    int64_t start = nue_time_ns();
    CHECK(p("poll", &one, 1u, 30) == 0 && one.happened == 0 && microseconds_since(start) >= 30'000);
    start = nue_time_ns();
    // Only a sleep.
    CHECK(p("poll", static_cast<PollEntry*>(nullptr), 0u, 20) == 0 && microseconds_since(start) >= 20'000);
    const auto later = [&](Box& b) { return std::thread([&b] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); b.add("!"); }); };
    std::thread t = later(box);
    CHECK(p("poll", &one, 1u, -1) == 1 && one.happened == kPollIn);
    t.join();
    box.bytes.clear();
    PollEntry two[] = {{d, kPollIn, 0}, {e, kPollIn, 0}};
    t = later(second);
    CHECK(p("poll", two, 2u, -1) == 1 && two[0].happened == 0 && two[1].happened == kPollIn);
    t.join();
    box.hung_up = true;                                                  // told without being asked for; and nobody can write to it any more
    one.wanted = kPollOut;
    CHECK(p("poll", &one, 1u, -1) == 1 && one.happened == kPollHungUp);
    box.hung_up = false;

    uint64_t readable[16] = {}, writable[16] = {}, strange[16] = {};
    const auto bits = [](std::initializer_list<int32_t> numbers) { uint64_t all = 0; for (const int32_t n : numbers) all |= uint64_t(1) << n; return all; };
    const Timeval none{0, 0}, short_time{0, 20'000};
    const Timeval* const for_ever = nullptr;
    uint64_t* const no_set = nullptr;
    readable[0] = bits({file, d, e});
    writable[0] = strange[0] = bits({d});
    readable[1] = 5;
    CHECK(p("select", e + 1, readable, writable, strange, &none) == 3 && readable[0] == bits({file, e}) && writable[0] == bits({d}) && strange[0] == 0 &&
          readable[1] == 5);
    second.bytes.clear();
    readable[0] = bits({d, e});
    // 64 and 66 are nobody's.
    CHECK(p("select", 1024, readable, no_set, no_set, &short_time) == -1 && services().get_errno() == kEBADF && readable[1] == 5);
    readable[1] = 0;
    start = nue_time_ns();
    CHECK(p("select", 1024, readable, no_set, no_set, &short_time) == 0 && readable[0] == 0 && microseconds_since(start) >= 20'000);
    readable[0] = bits({d, e});
    t = later(box);
    CHECK(p("select", e + 1, readable, no_set, no_set, for_ever) == 1 && readable[0] == bits({d}));
    t.join();
    const Timespec tiny{0, 1};
    CHECK(p("pselect", e + 1, readable, no_set, no_set, &tiny, no_set) == 1 && posix_fails(kEINVAL, "select", 1025, readable, no_set, no_set, &none));
    closed(file), closed(d), closed(e);
    CHECK(box.closed == 1 && second.closed == 1);
}

TEST_CASE(event_queues_about_files) {                                   // the queues are another package's; here is what they are told
    uint64_t queue = 0;
    CHECK_EQ(k("sceKernelCreateEqueue", &queue, "files"), 0);
    const auto next = [&] {                                              // the event that is there now, or an empty one
        KernelEvent e{};
        int32_t count = 0;
        const uint32_t at_once = 0;
        k("sceKernelWaitEqueue", queue, &e, 1, &count, &at_once);
        return count == 1 ? e : KernelEvent{};
    };
    const int32_t d = opened("/data/watched", kReadWrite | kCreate), other = opened("/data/WATCHED"), folder = opened("/data");
    CHECK(k("sceKernelAddReadEvent", queue, other, uint64_t(0), uint64_t(1)) == 0 && next().filter == 0);
    CHECK_EQ(k<int64_t>("sceKernelWrite", d, "0123456789", uint64_t(10)), 10);
    KernelEvent e = next();
    CHECK(e.filter == kFilterRead && e.ident == uint64_t(other) && e.data == 10 && e.user == 1);
    char text[10];
    CHECK(k<int64_t>("sceKernelRead", other, text, uint64_t(4)) == 4 && next().data == 6);
    CHECK(k<int64_t>("sceKernelRead", other, text, uint64_t(10)) == 6 && next().filter == 0 && k("sceKernelDeleteReadEvent", queue, other) == 0);
    CHECK(fails(kEBADF, "sceKernelAddReadEvent", queue, 700, uint64_t(0), uint64_t(1)));

    // What is told about a number of a file while something is done.
    constexpr uint32_t kDeleted = 1, kWritten = 2, kLonger = 4, kAttributes = 8, kLinks = 0x10, kRenamed = 0x20;
    const auto told = [&](int32_t number, const auto& action) {
        CHECK_EQ(k("sceKernelAddFileEvent", queue, number, 0x6Fu, uint64_t(2)), 0);
        const bool quiet = next().filter == 0;
        action();
        const KernelEvent heard = next();
        CHECK_EQ(k("sceKernelDeleteFileEvent", queue, number), 0);
        return quiet && heard.filter == -4 && heard.ident == uint64_t(number) ? heard.fflags : 0;
    };
    CHECK_EQ(told(other, [&] { k<int64_t>("sceKernelPwrite", d, "x", uint64_t(1), int64_t(0)); }), kWritten);
    CHECK_EQ(told(other, [&] { k<int64_t>("sceKernelPwrite", d, "x", uint64_t(1), int64_t(30)); }), kWritten | kLonger);
    CHECK_EQ(told(d, [&] { k("sceKernelFtruncate", d, int64_t(5)); }), kAttributes);
    CHECK_EQ(told(other, [&] { k("sceKernelChmod", "/data/watched", 0666); }), kAttributes);
    CHECK_EQ(told(folder, [&] { k("sceKernelMkdir", "/data/new", 0777); }), kWritten);
    CHECK_EQ(told(folder, [&] { closed(opened("/data/new/a", kWriteOnly | kCreate)); }), 0u);                          // not in this folder
    CHECK_EQ(told(folder, [&] { closed(opened("/data/b", kWriteOnly | kCreate)); }), kWritten);
    const int32_t b = opened("/data/b");
    CHECK_EQ(told(b, [&] { k("sceKernelRename", "/data/b", "/data/c"); }), kRenamed);
    closed(b);
    CHECK_EQ(told(other, [&] { k("sceKernelUnlink", "/data/watched"); }), kDeleted);
    CHECK(!fs::exists(g_folder / "data" / "b") && k("sceKernelUnlink", "/data/c") == 0 && k("sceKernelUnlink", "/data/new/a") == 0);
    // That a folder has one folder more or less is only told to who asks with kevent: sceKernelAddFileEvent refuses that bit.
    CHECK(fails(kEINVAL, "sceKernelAddFileEvent", queue, folder, kLinks, uint64_t(3)));
    const KernelEvent links{uint64_t(folder), -4, kEventAdd, kLinks, 0, 3};
    CHECK(k("kevent", int32_t(queue), &links, 1, &e, 0, kNoLimit) == 0 && next().filter == 0);
    CHECK_EQ(k("sceKernelRmdir", "/data/new"), 0);
    e = next();
    CHECK(e.filter == -4 && e.ident == uint64_t(folder) && e.fflags == kLinks && e.user == 3 && k("sceKernelDeleteEqueue", queue) == 0);
    closed(d), closed(other), closed(folder);
}

TEST_CASE(whole_files_locked) {
    const int32_t a = opened("/data/lock", kReadWrite | kCreate), b = opened("/data/LOCK", kReadWrite), twin = k("sceKernelDup", a);
    CHECK(k("sceKernelFlock", a, kLockShared) == 0 && k("sceKernelFlock", b, kLockShared | kLockNonBlock) == 0);
    CHECK(fails(kEAGAIN, "sceKernelFlock", b, kLockExclusive | kLockNonBlock) && k("sceKernelFlock", b, kUnlock) == 0 &&
          k("sceKernelFlock", a, kLockExclusive | kLockNonBlock) == 0);
    // The lock is the file's, by either number.
    CHECK(posix_fails(kEAGAIN, "flock", b, kLockShared | kLockNonBlock) && k("sceKernelFlock", twin, kLockExclusive | kLockNonBlock) == 0);
    CHECK(fails(kEAGAIN, "sceKernelOpen", "/data/lock", kReadOnly | kSharedLock | kNonBlock, 0) && fails(kEBADF, "sceKernelFlock", a, 0) &&
          fails(kEBADF, "sceKernelFlock", 700, kUnlock));
    std::atomic<int> taken{-1};
    std::thread waiting([&] { taken = k("sceKernelFlock", b, kLockExclusive); });
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    closed(a);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK_EQ(taken.load(), -1);
    closed(twin);                                                        // the last number goes, and the lock with it
    waiting.join();
    CHECK_EQ(taken.load(), 0);
    closed(b);
    closed(opened("/data/lock", kReadWrite | kExclusiveLock | kNonBlock));
    CHECK_EQ(k("sceKernelUnlink", "/data/lock"), 0);
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set_terminate(nue_test::on_terminate);
    g_folder = fs::temp_directory_path() / ("nue_ps4_aio_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(g_folder / "app");
    std::ofstream(g_folder / "app" / "readme.txt", std::ios::binary) << "read me";
    SystemConfig config;
    config.roots = {{"/app0", utf8(g_folder / "app") + "/", false}, {"/data", utf8(g_folder / "data") + "/", true}};
    config.io_threads = 1;                                               // so that the order of the requests is one that can be told
    add_system(config);
    g_gate = std::make_shared<Gate>();
    g_gate_number = descriptors().add(g_gate);
    RUN(in_order_of_priority);
    RUN(cancelled);
    RUN(waiting_for_requests);
    RUN(real_files);
    closed(g_gate_number);
    RUN(a_hundred_reads_and_some_cancelled);
    RUN(descriptors_of_others);
    RUN(waiting_for_several);
    RUN(event_queues_about_files);
    RUN(whole_files_locked);
    CHECK_EQ(opened("/app0/readme.txt"), 3);                             // nothing was left open
    closed(3);
    std::error_code error;
    fs::remove_all(g_folder, error);
    CHECK(!error);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
