// Thread-local variables: through a descriptor that the loader fills in (what a library does), through a distance from tpidr_el0 that it writes once (what the module that was
// there from the start may do), with a value to begin with, with none, and aligned.
#include "subject.hpp"

namespace {

thread_local uint32_t t_counter = 40;
thread_local uint64_t t_zero;                                                           // behind what the file has of the block
thread_local uint8_t t_bytes[100] = {1, 2, 3, 4, 5};
__attribute__((tls_model("initial-exec"))) thread_local uint32_t t_near = 7;
__attribute__((tls_model("initial-exec"))) thread_local double t_real = 0.125;
struct alignas(64) Line { uint32_t v[16]; };
thread_local Line t_line = {{9, 8, 7}};
thread_local uint32_t* t_own = nullptr;

NOINLINE uint32_t& counter() { return t_counter; }
NOINLINE uint32_t step(uint32_t by) {
    t_counter += by;
    t_zero += t_counter;
    t_bytes[t_counter % 100] ^= uint8_t(by);
    t_near = t_near * 3 + by;
    t_real = t_real * 1.5 + by;
    t_line.v[by & 15] += t_near;
    return t_counter ^ t_near;
}
NOINLINE uint32_t first_time(uint32_t v) {
    thread_local uint32_t remembered = hidden(v) * 2 + 1;                               // set by the first call of each thread
    return remembered++;
}

struct Shared {
    uint64_t sums[6];
    uint32_t aligned, own, place;
    uintptr_t addresses[6];
};
void work(void* user, uint32_t number) {
    Shared& s = *static_cast<Shared*>(user);
    Sum sum;
    t_own = &t_counter;
    for (uint32_t n = 0; n < 2000; ++n) sum.add(uint64_t(step(n % 7 + number) + first_time(number * 100)));
    sum.add(uint64_t(t_counter));
    sum.add(t_zero);
    sum.add(t_real);
    for (const uint8_t v : t_bytes) sum.add(uint64_t(v));
    for (const uint32_t v : t_line.v) sum.add(uint64_t(v));
    s.sums[number] = sum.value;
    s.addresses[number] = uintptr_t(&counter());
    __atomic_fetch_add(&s.aligned, uintptr_t(&t_line) % 64 == 0, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s.own, t_own == &counter(), __ATOMIC_RELAXED);
}

}  // namespace

SUBJECT(locals_of_threads) {
    static Shared s;
    say("%u %lu %u %f %u %u\n", t_counter, t_zero, t_near, t_real, uint32_t(t_bytes[4]), t_line.v[2]);
    step(3);
    run_threads(&work, &s, 6);
    for (const uint64_t v : s.sums) say("%lx ", v);
    say("\n%u aligned, %u its own\n", s.aligned, s.own);
    for (const uintptr_t a : s.addresses) s.place += a == uintptr_t(&t_counter);        // none was this thread's
    say("%u %lu %u %f, %u\n", t_counter, t_zero, t_near, t_real, s.place);              // and what they did is not seen here
}
