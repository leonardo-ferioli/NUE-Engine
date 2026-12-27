// Register widths, byte orders, and the arguments of the three calling conventions.
#include "nue_legacy/mips/abi.hpp"
#include "nue_test.h"

#include <vector>

using namespace nue::legacy::mips;

TEST_CASE(sign_extension) {
    Reg64 a = {};
    set32(a, 0x80000000u);
    CHECK(a.u64 == 0xFFFFFFFF80000000ull);
    Reg128 b = {};
    b.u64[1] = 0x1122334455667788ull;
    set32(b, 0xFFFFFFFEu);
    CHECK(b.s64[0] == -2);
    CHECK(b.u64[1] == 0x1122334455667788ull);
    CHECK_EQ(lo32(b), 0xFFFFFFFEu);
}

TEST_CASE(byte_order) {
    struct Shared { be<uint16_t> a; be<uint16_t> b; be<uint32_t> c; le<uint32_t> d; };
    static_assert(sizeof(Shared) == 12);
    Shared s = {};
    s.a = 0x1234;
    s.c = 0xA1B2C3D4u;
    s.d = 0xA1B2C3D4u;
    s.c += 1;
    const uint8_t* raw = reinterpret_cast<const uint8_t*>(&s);
    CHECK_EQ(int(raw[0]), 0x12);
    CHECK_EQ(int(raw[4]), 0xA1);
    CHECK_EQ(int(raw[7]), 0xD5);
    CHECK_EQ(int(raw[8]), 0xD4);
    alignas(8) uint8_t memory[16] = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK_EQ((load_memory<FlatBigEndianMemory, uint32_t>(memory, 0)), 0x01020304u);
    CHECK((load_memory<FlatBigEndianMemory, uint64_t>(memory, 0)) == 0x0102030405060708ull);
    CHECK_EQ(int(load_memory<FlatBigEndianMemory, int16_t>(memory, 2)), 0x0304);
    store_memory<FlatBigEndianMemory, uint16_t>(memory, 8, 0xBEEF);
    CHECK_EQ(int(memory[8]), 0xBE);
}

struct N64Env { using Context = Vr4300Context; using Memory = FlatBigEndianMemory; static constexpr Abi abi = Abi::o32; };
struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi32; };
struct EeEnv { using Context = R5900Context; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi64; };

// osSetTimer(timer, countdown, interval, queue, message): a0, a2:a3 with the high word first, then the stack from sp + 16.
TEST_CASE(o32_big_endian) {
    alignas(16) uint8_t memory[256] = {};
    Vr4300Context c;
    set32(c.r[4], 0x100);
    set32(c.r[6], 0x11111111);
    set32(c.r[7], 0x22222222);
    set32(c.r[29], 64);
    store_memory<FlatBigEndianMemory, uint32_t>(memory, 64 + 16, 0x33333333);
    store_memory<FlatBigEndianMemory, uint32_t>(memory, 64 + 20, 0x44444444);
    store_memory<FlatBigEndianMemory, uint32_t>(memory, 64 + 24, 0x55555555);
    Arguments<N64Env> a(c, memory);
    CHECK_EQ(a.next<uint32_t>(), 0x100u);
    CHECK(a.next<uint64_t>() == 0x1111111122222222ull);
    CHECK(a.next<uint64_t>() == 0x3333333344444444ull);
    CHECK_EQ(a.next<uint32_t>(), 0x55555555u);
    c.f[12].f32 = 1.5f;
    c.f[14].f32 = 2.5f;
    Arguments<N64Env> f(c, memory);
    CHECK(f.next<float>() == 1.5f);
    CHECK(f.next<float>() == 2.5f);
    set_result<N64Env, uint64_t>(c, 0x0102030405060708ull);
    CHECK_EQ(lo32(c.r[2]), 0x01020304u);
    CHECK((result<N64Env, uint64_t>(c)) == 0x0102030405060708ull);
}

TEST_CASE(eabi32) {
    alignas(16) uint8_t memory[256] = {};
    AllegrexContext c;
    for (uint32_t i = 0; i < 8; ++i) set32(c.r[4 + i], 10 + i);
    c.f[12].f32 = 0.5f;
    set32(c.r[29], 64);
    store_memory<FlatMemory, uint32_t>(memory, 64, 99);
    Arguments<PspEnv> a(c, memory);
    CHECK_EQ(a.next<int32_t>(), 10);
    CHECK(a.next<float>() == 0.5f);                                // floats do not take a place among the integers
    CHECK(a.next<uint64_t>() == (uint64_t(13) << 32 | 12));        // the aligned pair a2:a3, low word first
    for (int i = 14; i < 18; ++i) CHECK_EQ(a.next<int32_t>(), i);
    CHECK_EQ(a.next<int32_t>(), 99);                               // the ninth, at the stack pointer
}

TEST_CASE(eabi64) {
    alignas(16) uint8_t memory[256] = {};
    R5900Context c;
    set64(c.r[4], 0x1122334455667788ull);
    set32(c.r[5], uint32_t(-3));
    Arguments<EeEnv> a(c, memory);
    CHECK(a.next<uint64_t>() == 0x1122334455667788ull);
    CHECK_EQ(a.next<int32_t>(), -3);
    set_result<EeEnv, int32_t>(c, -1);
    CHECK(c.r[2].s64[0] == -1);
}

TEST_MAIN_BEGIN
RUN(sign_extension);
RUN(byte_order);
RUN(o32_big_endian);
RUN(eabi32);
RUN(eabi64);
TEST_MAIN_END
