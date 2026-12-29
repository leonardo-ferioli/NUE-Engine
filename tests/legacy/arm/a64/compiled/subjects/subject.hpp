// What a subject may use. Each file of this folder is compiled twice: by clang for 64-bit ARM (SUBJECT_GUEST), whose code is recompiled, and for this machine. Both say what
// they calculate, and the two texts have to be the same. So a subject says only what the language defines: no address, no size of a structure with pointers, no result of a
// conversion that does not fit.
#pragma once
#include <stddef.h>
#include <stdint.h>
#if defined(SUBJECT_GUEST)
namespace std {
template <class E> class initializer_list {                                             // what a list in braces is to the compiler. The library that has it is not there
public:
    constexpr const E* begin() const { return first_; }
    constexpr const E* end() const { return first_ + count_; }
private:
    constexpr initializer_list(const E* first, size_t count) : first_(first), count_(count) {}
    const E* first_;
    size_t count_;
};
}  // namespace std
#else
#include <initializer_list>
#endif

#define IMPORT extern "C" __attribute__((visibility("default")))
#define SUBJECT_AS_WRITTEN(name) extern "C" __attribute__((visibility("default"))) void subject_##name()
#define SUBJECT(name) SUBJECT_AS_WRITTEN(name)                                          // in atomics.inc the name is a macro
#define NOINLINE __attribute__((noinline))

// %d %u %x: 32 bits, with an l before the letter 64; %f: a double, as its bits; %s; %c. A value that is no number is `nan`: which one, the processors do not agree on.
IMPORT void say(const char* format, ...);
// Starts threads that each call f(user, 0), f(user, 1) and so on, and waits for all.
IMPORT void run_threads(void (*f)(void* user, uint32_t number), void* user, uint32_t count);

// Hides a value from the compiler, so that it cannot calculate the answer itself.
template <class T> inline T hidden(T v) {
    volatile T there = v;
    return there;
}
// Many results in one number.
struct Sum {
    uint64_t value = 0xCBF29CE484222325;
    void add(uint64_t v) {
        for (int n = 0; n < 8; ++n) value = (value ^ (v >> (8 * n) & 0xFF)) * 0x100000001B3;
    }
    void add(double v) {
        uint64_t bits;
        __builtin_memcpy(&bits, &v, 8);
        add(v != v ? uint64_t(0x7FF8000000000000) : bits);
    }
};
// Numbers from 0 to 2^32 - 1 in no order that matters.
struct Random {
    uint64_t state;
    explicit Random(uint64_t seed) : state(seed * 2 + 1) {}
    uint32_t next() {
        const uint64_t old = state;
        state = old * 6364136223846793005u + 1442695040888963407u;
        const uint32_t mixed = uint32_t((old >> 18 ^ old) >> 27), turn = uint32_t(old >> 59);
        return mixed >> turn | mixed << (-turn & 31);
    }
    uint64_t next64() { const uint64_t high = next(); return high << 32 | next(); }
};
