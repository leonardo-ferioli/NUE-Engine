// The read-write lock: its counters, which are the title's memory, and who gets in when.
#include "test_core.hpp"
#include "ex/read_write_lock.hpp"

using namespace core_test;
using ex::ReadWriteLock;

static bool counts(Console& c, uint32_t lock, int32_t count, uint32_t writers, uint32_t readers, uint32_t reading) {
    const ReadWriteLock& l = *c.k.ptr<ReadWriteLock>(lock);
    const bool same = l.LockCount == count && l.WritersWaiting == writers && l.ReadersWaiting == readers && l.Readers == reading;
    if (!same) std::printf("  lock: %d %u %u %u\n", int(l.LockCount), unsigned(l.WritersWaiting), unsigned(l.ReadersWaiting), unsigned(l.Readers));
    return same;
}

TEST_CASE(alone) {
    Console c;
    const uint32_t lock = c.memory(sizeof(ReadWriteLock));
    c.call("ExInitializeReadWriteLock", {lock});
    CHECK(counts(c, lock, -1, 0, 0, 0));
    const ReadWriteLock& l = *c.k.ptr<ReadWriteLock>(lock);
    CHECK(l.WriterTurn.Header.Type == kSynchronizationEvent && l.WriterTurn.Header.Size == 4 && l.WriterTurn.Header.WaitListHead.Flink == lock + 16 + 8);
    CHECK(l.ReaderTurn.Header.Type == kSemaphoreObject && l.ReaderTurn.Header.Size == 5 && l.ReaderTurn.Limit == 0x7FFFFFFF && l.ReaderTurn.Header.WaitListHead.Blink == lock + 32 + 8);

    c.call("ExAcquireReadWriteLockExclusive", {lock});
    CHECK(counts(c, lock, 0, 0, 0, 0));
    c.call("ExReleaseReadWriteLock", {lock});
    CHECK(counts(c, lock, -1, 0, 0, 0));
    for (uint32_t n = 1; n <= 3; ++n) {
        c.call("ExAcquireReadWriteLockShared", {lock});
        CHECK(counts(c, lock, int32_t(n) - 1, 0, 0, n));
    }
    for (uint32_t n = 3; n-- > 0;) {
        c.call("ExReleaseReadWriteLock", {lock});
        CHECK(counts(c, lock, int32_t(n) - 1, 0, 0, n));
    }
    CHECK(l.WriterTurn.Header.SignalState == 0 && l.ReaderTurn.Header.SignalState == 0);
}

// Threads of one priority, which run in the order they were made and give way with yield().
static std::string t_trace;
static uint32_t t_lock;
static void take(X86Context& ctx, const char* how) { t_console->call(ctx, how, {t_lock}); }
static void give(X86Context& ctx) { t_console->call(ctx, "ExReleaseReadWriteLock", {t_lock}); }
static void turn() { t_console->bridge.processor().yield(); }

static uint32_t writer(X86Context& ctx, uint32_t name) {
    take(ctx, "ExAcquireReadWriteLockExclusive");
    t_trace += char(name);
    turn();
    t_trace += char(name);
    give(ctx);
    return 0;
}
static uint32_t reader(X86Context& ctx, uint32_t name) {
    take(ctx, "ExAcquireReadWriteLockShared");
    t_trace += char(name);
    turn();
    t_trace += char(name);
    give(ctx);
    return 0;
}
static uint32_t first_writer(X86Context& ctx, uint32_t) {
    Running& c = static_cast<Running&>(*t_console);
    Processor& cpu = c.bridge.processor();
    t_lock = c.memory(sizeof(ReadWriteLock));
    c.call(ctx, "ExInitializeReadWriteLock", {t_lock});
    take(ctx, "ExAcquireReadWriteLockExclusive");
    const uint32_t w = c.routine<&writer>("writer"), r = c.routine<&reader>("reader");
    cpu.create({.start_routine = r, .start_context = 'a'});
    cpu.create({.start_routine = w, .start_context = 'W'});
    cpu.create({.start_routine = r, .start_context = 'b'});
    turn();
    CHECK(counts(c, t_lock, 3, 1, 2, 0));                   // all three wait
    CHECK(t_trace.empty());
    t_trace += '|';
    give(ctx);                                              // the readers before the writer
    CHECK(counts(c, t_lock, 2, 1, 0, 2));
    cpu.create({.start_routine = r, .start_context = 'c'});  // comes while the writer waits
    for (int n = 0; n < 10; ++n) turn();
    CHECK(counts(c, t_lock, -1, 0, 0, 0));
    return 0;
}
TEST_CASE(together) {
    t_trace.clear();
    Running c;
    const int code = c.run<&first_writer>();
    if (code == -1 && c.fault.find("is not written yet") != std::string::npos) {
        std::printf("  not tested: a thread that has to wait needs ke/, which is not there yet\n");
        return;
    }
    CHECK_EQ(code, 0);
    if (t_trace != "|ababWWcc") std::printf("  %s\n", t_trace.c_str());
    CHECK(t_trace == "|ababWWcc");
}

TEST_MAIN_BEGIN
    RUN(alone);
    RUN(together);
TEST_MAIN_END
