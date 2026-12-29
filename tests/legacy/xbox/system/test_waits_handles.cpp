// The same objects by handle: NtCreate..., NtWaitFor..., NtQuery..., names, what a wrong handle gives, and a handle that is closed while somebody waits.
#include "test_threads.hpp"

using namespace threads_test;

static uint32_t t_out;                                      // 16 bytes for results
static uint32_t& out(unsigned n = 0) { return c().word(t_out + 4 * n); }
static uint32_t named(std::string_view name, uint32_t flags = 0) {
    const uint32_t at = c().memory(sizeof(ObjectAttributes));
    *k().ptr<ObjectAttributes>(at) = {name.empty() || name[0] != '\\' ? 0xFFFFFFFCu : 0u, c().ansi(name), flags};
    return at;
}
static uint32_t wait_handle(X86Context& ctx, uint32_t handle, uint32_t limit = 0) { return call(ctx, "NtWaitForSingleObject", {handle, 0, limit}); }
static uint32_t at_once() { return in_us(0); }

static uint32_t objects(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    // Events
    CHECK_EQ(call(ctx, "NtCreateEvent", {t_out, 0, 1, 1}), 0u);
    const uint32_t e = out();
    CHECK_EQ(call(ctx, "NtCreateEvent", {t_out, 0, 2, 0}), uint32_t(kStatusInvalidParameter));
    CHECK(call(ctx, "NtQueryEvent", {e, t_out}) == 0 && out(0) == 1 && out(1) == 1);
    CHECK_EQ(wait_handle(ctx, e), 0u);
    CHECK_EQ(wait_handle(ctx, e, at_once()), uint32_t(kStatusTimeout));
    CHECK(call(ctx, "NtSetEvent", {e, t_out}) == 0 && out() == 0);
    CHECK(call(ctx, "NtSetEvent", {e, t_out}) == 0 && out() == 1);
    CHECK_EQ(call(ctx, "NtClearEvent", {e}), 0u);
    CHECK_EQ(wait_handle(ctx, e, at_once()), uint32_t(kStatusTimeout));
    CHECK(call(ctx, "NtPulseEvent", {e, 0}) == 0 && call(ctx, "NtQueryEvent", {e, t_out}) == 0 && out(1) == 0);
    // Semaphores
    CHECK_EQ(call(ctx, "NtCreateSemaphore", {t_out, 0, 1, 3}), 0u);
    const uint32_t s = out();
    CHECK_EQ(call(ctx, "NtCreateSemaphore", {t_out, 0, 4, 3}), uint32_t(kStatusInvalidParameter));
    CHECK_EQ(call(ctx, "NtCreateSemaphore", {t_out, 0, 0, 0}), uint32_t(kStatusInvalidParameter));
    CHECK(call(ctx, "NtReleaseSemaphore", {s, 2, t_out}) == 0 && out() == 1);
    CHECK_EQ(call(ctx, "NtReleaseSemaphore", {s, 1, t_out}), uint32_t(kStatusSemaphoreLimit));      // a status, not an exception
    CHECK_EQ(call(ctx, "NtReleaseSemaphore", {s, 0, t_out}), uint32_t(kStatusInvalidParameter));
    CHECK(call(ctx, "NtQuerySemaphore", {s, t_out}) == 0 && out(0) == 3 && out(1) == 3);
    // Mutants
    CHECK_EQ(call(ctx, "NtCreateMutant", {t_out, 0, 1}), 0u);
    const uint32_t m = out();
    CHECK(call(ctx, "NtQueryMutant", {m, t_out}) == 0 && out(0) == 0 && (out(1) & 0xFFFF) == 1);
    CHECK_EQ(wait_handle(ctx, m), 0u);
    CHECK(call(ctx, "NtReleaseMutant", {m, t_out}) == 0 && int32_t(out()) == -1);
    CHECK(call(ctx, "NtReleaseMutant", {m, t_out}) == 0 && out() == 0);
    CHECK_EQ(call(ctx, "NtReleaseMutant", {m, t_out}), uint32_t(kStatusMutantNotOwned));
    // Several: any, all, and what is always there
    const uint32_t handles = c().memory(12);
    c().word(handles) = e;
    c().word(handles + 4) = m;
    c().word(handles + 8) = s;
    CHECK_EQ(call(ctx, "NtWaitForMultipleObjectsEx", {3, handles, 1, 1, 0, 0}), 1u);
    CHECK_EQ(call(ctx, "NtWaitForMultipleObjectsEx", {3, handles, 0, 1, 0, at_once()}), uint32_t(kStatusTimeout));
    CHECK_EQ(call(ctx, "NtWaitForMultipleObjectsEx", {0, handles, 0, 1, 0, 0}), uint32_t(kStatusInvalidParameter));
    CHECK_EQ(call(ctx, "NtWaitForMultipleObjectsEx", {65, handles, 0, 1, 0, 0}), uint32_t(kStatusInvalidParameter));
    // Wrong ones
    CHECK_EQ(wait_handle(ctx, 0x7770), uint32_t(kStatusInvalidHandle));
    CHECK_EQ(call(ctx, "NtSetEvent", {m, 0}), uint32_t(kStatusObjectTypeMismatch));
    CHECK_EQ(call(ctx, "NtReleaseMutant", {e, 0}), uint32_t(kStatusObjectTypeMismatch));
    c().word(handles + 4) = 0x7770;
    CHECK_EQ(call(ctx, "NtWaitForMultipleObjectsEx", {3, handles, 1, 1, 0, 0}), uint32_t(kStatusInvalidHandle));
    // An owned mutant whose last handle goes leaves its owner's list.
    CHECK_EQ(call(ctx, "NtCreateMutant", {t_out, 0, 1}), 0u);
    const uint32_t mine = cpu().current().kthread + uint32_t(offsetof(KThread, MutantListHead));
    CHECK_EQ(k().objects.close(out()), kStatusSuccess);
    CHECK_EQ(k().objects.close(m), kStatusSuccess);          // it was taken once more in the wait for several
    CHECK(is_empty(k(), mine));
    return 0;
}
TEST_CASE(by_handle) { CHECK_EQ(stage<&objects>(), 0); }

static uint32_t names(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    CHECK_EQ(call(ctx, "NtCreateEvent", {t_out, named("Ready"), 0, 0}), 0u);
    const uint32_t first = out();
    CHECK_EQ(call(ctx, "NtCreateEvent", {t_out, named("ready"), 0, 0}), uint32_t(kStatusObjectNameCollision));
    CHECK_EQ(call(ctx, "NtCreateEvent", {t_out, named("Ready", 0x80), 0, 1}), uint32_t(kStatusObjectNameExists));
    const uint32_t second = out();
    CHECK(second != first);
    CHECK_EQ(call(ctx, "NtSetEvent", {second, 0}), 0u);
    CHECK_EQ(wait_handle(ctx, first), 0u);                  // one object
    CHECK_EQ(call(ctx, "NtCreateMutant", {t_out, named("Ready", 0x80), 1}), uint32_t(kStatusObjectTypeMismatch));
    CHECK(is_empty(k(), cpu().current().kthread + uint32_t(offsetof(KThread, MutantListHead))));       // the mutant that was not needed left no trace
    return 0;
}
TEST_CASE(by_name) { CHECK_EQ(stage<&names>(), 0); }

// A handle that goes while somebody waits: the object stays until the wait is over.
static uint32_t t_event;
static uint32_t outlives(X86Context& ctx, uint32_t) {
    t_trace += wait_handle(ctx, t_event, in_us(2000)) == uint32_t(kStatusTimeout) ? 'T' : '?';
    return 0;
}
static uint32_t closes(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    call(ctx, "NtCreateEvent", {t_out, 0, 0, 0});
    t_event = out();
    uint32_t body = 0;
    CHECK_EQ(k().objects.find(t_event, ObjectType::Event, body), kStatusSuccess);
    start<&outlives>();
    cpu().yield();
    CHECK_EQ(k().objects.close(t_event), kStatusSuccess);
    CHECK(k().objects.type(body) == ObjectType::Event);
    sleep_us(ctx, 3000);
    CHECK(k().objects.type(body) == ObjectType::Any);
    return 0;
}
TEST_CASE(closed_meanwhile) {
    CHECK_EQ(stage<&closes>(), 0);
    CHECK(traced("T"));
}

// Two threads that hand the turn to each other, signalling one event and waiting for the other in one step.
static uint32_t t_ping, t_pong;
static uint32_t pong(X86Context& ctx, uint32_t) {
    CHECK_EQ(wait_handle(ctx, t_ping), 0u);
    for (int n = 0; n < 3; ++n) {
        t_trace += 'o';
        CHECK_EQ(call(ctx, "NtSignalAndWaitForSingleObjectEx", {t_pong, t_ping, 1, 0, 0}), 0u);
    }
    return 0;
}
static uint32_t ping(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    call(ctx, "NtCreateEvent", {t_out, 0, 1, 0});
    t_ping = out();
    call(ctx, "NtCreateEvent", {t_out, 0, 1, 0});
    t_pong = out();
    start<&pong>(0, 12);                                    // above this one: the signal alone would run it before the wait begins
    cpu().reschedule();
    for (int n = 0; n < 3; ++n) {
        t_trace += 'i';
        CHECK_EQ(call(ctx, "NtSignalAndWaitForSingleObjectEx", {t_ping, t_pong, 1, 0, 0}), 0u);
    }
    call(ctx, "NtSetEvent", {t_ping, 0});
    call(ctx, "NtCreateSemaphore", {t_out, 0, 0, 1});
    const uint32_t s = out();
    CHECK_EQ(call(ctx, "NtSignalAndWaitForSingleObjectEx", {s, s, 1, 0, at_once()}), 0u);
    call(ctx, "NtCreateMutant", {t_out, 0, 0});
    CHECK_EQ(call(ctx, "NtSignalAndWaitForSingleObjectEx", {out(), s, 1, 0, at_once()}), uint32_t(kStatusMutantNotOwned));
    CHECK_EQ(call(ctx, "NtSignalAndWaitForSingleObjectEx", {0xFFFFFFFE, s, 1, 0, at_once()}), uint32_t(kStatusObjectTypeMismatch));
    return 0;
}
TEST_CASE(signal_and_wait) {
    CHECK_EQ(stage<&ping>(), 0);
    CHECK(traced("ioioio"));
}

// NtWaitForSingleObjectEx: the mode says whether APCs of the user end the wait.
static void called(X86Context&, uint32_t first, uint32_t, uint32_t) { t_trace += char(first); }
static uint32_t modes(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    CHECK_EQ(call(ctx, "NtCreateEvent", {t_out, 0, 1, 0}), 0u);
    const uint32_t e = out();
    const auto wait_in = [&](uint32_t mode, uint32_t listens, uint32_t limit) { return call(ctx, "NtWaitForSingleObjectEx", {e, mode, listens, limit}); };
    CHECK_EQ(call(ctx, "NtQueueApcThread", {0xFFFFFFFE, c().routine<&called>(), 'a', 0, 0}), 0u);
    CHECK_EQ(wait_in(1, 0, in_us(10)), uint32_t(kStatusTimeout));
    CHECK_EQ(wait_in(0, 1, in_us(10)), uint32_t(kStatusTimeout));
    t_trace += '.';
    CHECK_EQ(wait_in(1, 1, 0), uint32_t(kStatusUserApc));
    CHECK_EQ(call(ctx, "NtSetEvent", {e, 0}), 0u);
    CHECK_EQ(wait_in(1, 1, 0), 0u);
    CHECK_EQ(call(ctx, "NtWaitForSingleObjectEx", {0x7770, 1, 1, 0}), uint32_t(kStatusInvalidHandle));
    return 0;
}
TEST_CASE(with_a_mode) {
    CHECK_EQ(stage<&modes>(), 0);
    CHECK(traced(".a"));
}

TEST_MAIN_BEGIN
    RUN(by_handle);
    RUN(by_name);
    RUN(closed_meanwhile);
    RUN(signal_and_wait);
    RUN(with_a_mode);
TEST_MAIN_END
