// Queues of the kernel (KQUEUE), the completion ports on top of them, and device queues.
#include "test_threads.hpp"

using namespace threads_test;

// ---------------------------------------------------------------------------------------------------- KQUEUE
static uint32_t t_queue;
static KQueue& queue() { return *k().ptr<KQueue>(t_queue); }
static uint32_t entry(uint32_t letter) {
    const uint32_t at = c().memory(12);
    c().word(at + 8) = letter;
    return at;
}
static uint32_t worker(X86Context& ctx, uint32_t name) {
    for (;;) {
        const uint32_t e = call(ctx, "KeRemoveQueue", {t_queue, 0, in_us(1000)});
        if (e == uint32_t(kStatusTimeout)) break;
        const char letter = char(c().word(e + 8));
        t_trace += char(name);
        t_trace += letter;
        if (letter == 's') sleep_us(ctx, 100);              // waits for something else: the queue lets another one in
    }
    t_trace += 'T';
    return 0;
}
static uint32_t one_at_a_time(X86Context& ctx, uint32_t) {
    t_queue = c().memory(sizeof(KQueue));
    call(ctx, "KeInitializeQueue", {t_queue, 1});
    start<&worker>('a');
    start<&worker>('b');
    cpu().yield();
    CHECK(queue().CurrentCount == 0 && queue().MaximumCount == 1);
    CHECK_EQ(call(ctx, "KeInsertQueue", {t_queue, entry('1')}), 0u);
    CHECK_EQ(queue().CurrentCount, 1u);                     // for b, which came last
    CHECK_EQ(call(ctx, "KeInsertQueue", {t_queue, entry('s')}), 0u);
    CHECK_EQ(call(ctx, "KeInsertQueue", {t_queue, entry('3')}), 1u);
    CHECK_EQ(state(t_queue), 2);
    turn();
    sleep_us(ctx, 3000);
    CHECK(queue().CurrentCount == 0 && state(t_queue) == 0 && is_empty(k(), t_queue + uint32_t(offsetof(KQueue, ThreadListHead))));
    return 0;
}
TEST_CASE(workers) {
    CHECK_EQ(stage<&one_at_a_time>(), 0);
    CHECK(traced("b1bs.a3TT"));
}

static uint32_t two_at_a_time(X86Context& ctx, uint32_t) {
    t_queue = c().memory(sizeof(KQueue));
    call(ctx, "KeInitializeQueue", {t_queue, 2});
    for (const uint32_t name : {'a', 'b', 'c'}) start<&worker>(name);
    cpu().yield();
    for (const uint32_t letter : {'1', '2', '3'}) call(ctx, "KeInsertQueue", {t_queue, entry(letter)});
    CHECK(queue().CurrentCount == 2 && state(t_queue) == 1);
    turn();                                                 // c takes the third as well, because it asks first
    sleep_us(ctx, 3000);
    return 0;
}
TEST_CASE(two_workers) {
    CHECK_EQ(stage<&two_at_a_time>(), 0);
    CHECK(traced("c1c3b2.TTT"));
}

static uint32_t rundown(X86Context& ctx, uint32_t) {
    t_queue = c().memory(sizeof(KQueue));
    call(ctx, "KeInitializeQueue", {t_queue, 0});
    CHECK_EQ(queue().MaximumCount, 1u);                     // as many as there are processors
    const uint32_t x = entry('x'), y = entry('y');
    call(ctx, "KeInsertQueue", {t_queue, x});
    CHECK_EQ(call(ctx, "KeInsertHeadQueue", {t_queue, y}), 1u);
    CHECK_EQ(call(ctx, "KeRundownQueue", {t_queue}), y);
    CHECK(c().word(y) == x && c().word(x) == y);            // the entries are a circle without a head
    CHECK_EQ(call(ctx, "KeRundownQueue", {t_queue}), 0u);
    CHECK_EQ(call(ctx, "KeRemoveQueue", {t_queue, 0, in_us(0)}), uint32_t(kStatusTimeout));
    CHECK_EQ(block(self()).Queue, t_queue);
    // Two queues: a thread belongs to the one it asked last.
    const uint32_t other = c().memory(sizeof(KQueue));
    call(ctx, "KeInitializeQueue", {other, 0});
    CHECK_EQ(call(ctx, "KeRemoveQueue", {other, 0, in_us(10)}), uint32_t(kStatusTimeout));
    CHECK(block(self()).Queue == other && queue().CurrentCount == 0 && k().ptr<KQueue>(other)->CurrentCount == 1);
    return 0;
}
TEST_CASE(end_of_a_queue) { CHECK_EQ(stage<&rundown>(), 0); }

// ---------------------------------------------------------------------------------------------------- completion ports
static uint32_t t_port, t_out;                              // key, context, status, information; and a handle or a count
static uint32_t& out(unsigned n) { return c().word(t_out + 4 * n); }
static uint32_t remove_packet(X86Context& ctx, uint32_t limit) { return call(ctx, "NtRemoveIoCompletion", {t_port, t_out, t_out + 4, t_out + 8, limit}); }
static uint32_t takes_packets(X86Context& ctx, uint32_t) {
    while (remove_packet(ctx, in_us(1000)) == 0) t_trace += char(out(0));
    t_trace += 'T';
    return 0;
}
static uint32_t port(X86Context& ctx, uint32_t) {
    t_out = c().memory(24);
    CHECK_EQ(call(ctx, "NtCreateIoCompletion", {t_out + 16, 0x1F0003, 0, 1}), 0u);
    t_port = out(4);
    CHECK_EQ(remove_packet(ctx, in_us(100)), uint32_t(kStatusTimeout));
    CHECK_EQ(call(ctx, "NtSetIoCompletion", {t_port, 1, 2, 3, 4}), 0u);
    uint32_t body = 0;
    CHECK_EQ(k().objects.find(t_port, ObjectType::IoCompletion, body), kStatusSuccess);
    CHECK_EQ(call(ctx, "IoSetIoCompletion", {body, 5, 6, uint32_t(kStatusEndOfFile), 8}), 0u);
    CHECK(call(ctx, "NtQueryIoCompletion", {t_port, t_out + 20}) == 0 && out(5) == 2);
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {t_port, 0, in_us(0)}), 0u);            // something is there
    CHECK(remove_packet(ctx, 0) == 0 && out(0) == 1 && out(1) == 2 && out(2) == 3 && out(3) == 4);
    CHECK(remove_packet(ctx, 0) == 0 && out(0) == 5 && out(1) == 6 && out(2) == uint32_t(kStatusEndOfFile) && out(3) == 8);
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {t_port, 0, in_us(0)}), uint32_t(kStatusTimeout));

    start<&takes_packets>();
    sleep_us(ctx, 10);
    for (const uint32_t key : {'x', 'y', 'z'}) CHECK(k().dispatcher.post_completion(body, key, 0, 0, 0));      // as a request that ends
    sleep_us(ctx, 2000);

    CHECK_EQ(call(ctx, "NtSetIoCompletion", {0x7770, 1, 2, 3, 4}), uint32_t(kStatusInvalidHandle));
    CHECK_EQ(call(ctx, "NtRemoveIoCompletion", {0xFFFFFFFE, t_out, t_out + 4, t_out + 8, 0}), uint32_t(kStatusObjectTypeMismatch));
    call(ctx, "NtSetIoCompletion", {t_port, 1, 2, 3, 4});
    CHECK_EQ(k().objects.close(t_port), kStatusSuccess);    // with a packet in it, and with a thread that belongs to it
    CHECK(k().objects.type(body) == ObjectType::Any && block(self()).Queue == 0);
    return 0;
}
TEST_CASE(completion_port) {
    CHECK_EQ(stage<&port>(), 0);
    CHECK(traced("xyzT"));
}

// ---------------------------------------------------------------------------------------------------- device queues
TEST_CASE(device_queue) {
    Console c;
    const uint32_t q = c.memory(12);
    uint32_t e[6];
    for (uint32_t& at : e) at = c.memory(16);
    c.call("KeInitializeDeviceQueue", {q});
    CHECK(c.word(q) == (20 | 12 << 16) && c.word(q + 4) == q + 4 && c.word(q + 8) == q + 4);
    CHECK_EQ(c.call("KeInsertDeviceQueue", {q, e[0]}), 0u);                             // the device was free, and takes it
    CHECK_EQ(c.byte(q + 3), 1);
    CHECK(c.call("KeInsertDeviceQueue", {q, e[1]}) == 1 && c.call("KeInsertDeviceQueue", {q, e[2]}) == 1);
    CHECK(c.call("KeRemoveDeviceQueue", {q}) == e[1] && c.byte(e[1] + 12) == 0 && c.byte(e[2] + 12) == 1);
    CHECK(c.call("KeRemoveEntryDeviceQueue", {q, e[2]}) == 1 && c.call("KeRemoveEntryDeviceQueue", {q, e[2]}) == 0);
    CHECK(c.call("KeRemoveDeviceQueue", {q}) == 0 && c.byte(q + 3) == 0);               // free again

    CHECK_EQ(c.call("KeInsertByKeyDeviceQueue", {q, e[0], 1}), 0u);
    const uint32_t keys[] = {50, 20, 30, 30};
    for (unsigned n = 0; n < 4; ++n) CHECK_EQ(c.call("KeInsertByKeyDeviceQueue", {q, e[n + 1], keys[n]}), 1u);
    CHECK_EQ(c.call("KeRemoveByKeyDeviceQueue", {q, 25}), e[3]);
    CHECK_EQ(c.call("KeRemoveByKeyDeviceQueue", {q, 31}), e[1]);
    CHECK_EQ(c.call("KeRemoveByKeyDeviceQueue", {q, 31}), e[2]);                        // from the beginning again
    CHECK_EQ(c.call("KeRemoveByKeyDeviceQueue", {q, 30}), e[4]);
    CHECK_EQ(c.call("KeRemoveByKeyDeviceQueue", {q, 0}), 0u);
}

TEST_MAIN_BEGIN
    RUN(workers);
    RUN(two_workers);
    RUN(end_of_a_queue);
    RUN(completion_port);
    RUN(device_queue);
TEST_MAIN_END
