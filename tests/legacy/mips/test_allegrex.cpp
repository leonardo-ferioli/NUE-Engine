// The whole-number instructions that only the PSP has, or has in another place than MIPS32, through the whole path. What is expected is counted bit by bit here.
#include "allegrex.h"

#include "allegrex_fields.hpp"
#include "mips/pipeline_machine.hpp"
#include "nue_test.h"

#include <iterator>

using namespace nue::legacy::mips::test;

struct PspEnv { using Context = AllegrexContext; using Memory = FlatMemory; static constexpr Abi abi = Abi::eabi32; };
using Machine = PipelineMachine<PspEnv>;
static constexpr const char* kGuest = NUE_GUEST_DIR_allegrex "/allegrex.nmp";

static constexpr uint32_t kValues[] = {0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0x12345678, 0x00000080, 0x0000807F, 0xFFFF0000, 0x00018000, 0xDEADBEEF, 0xAAAAAAAA, 0x0F0F1234, 0x00000020, 0x0000001F};

static bool bit(uint32_t v, unsigned n) { return n < 32 && (v >> n & 1); }
template <class F> static uint32_t bits(F f) { uint32_t v = 0; for (unsigned n = 0; n < 32; ++n) if (f(n)) v |= 1u << n; return v; }

TEST_CASE(bit_fields) {
    Machine m(kGuest, psp32_module);
    for (const allegrex_guest::Field& f : allegrex_guest::kFields) for (const uint32_t a : kValues) for (const uint32_t b : kValues) {
        CHECK_EQ(m.call(("ext" + f.name()).c_str(), a, b), bits([&](unsigned n) { return n < f.size && bit(a, n + f.lsb); }));
        if (f.lsb + f.size <= 32) CHECK_EQ(m.call(("ins" + f.name()).c_str(), a, b), bits([&](unsigned n) { return n >= f.lsb && n < f.lsb + f.size ? bit(a, n - f.lsb) : bit(b, n); }));
    }
    for (const uint32_t a : kValues) CHECK_EQ(m.call("ins_backwards", a, 0x5A5A5A5Au), 0x5A5A5A5Au);
}

// The two differ in one bit of the word, and a decoder for MIPS32 without that bit takes every rotation for a shift
TEST_CASE(rotations_and_shifts) {
    Machine m(kGuest, psp32_module);
    for (const uint32_t a : kValues) for (unsigned by = 0; by < 32; ++by) {
        const uint32_t turned = bits([&](unsigned n) { return bit(a, (n + by) % 32); }), moved = bits([&](unsigned n) { return bit(a, n + by); });
        CHECK_EQ(m.call(("rotr_" + std::to_string(by)).c_str(), a, 0u), turned);
        CHECK_EQ(m.call(("srl_" + std::to_string(by)).c_str(), a, 0u), moved);
        for (const uint32_t more : {0u, 32u, 0xFFFFFFE0u}) {                              // only the low five bits count
            CHECK_EQ(m.call("rotrv", a, by + more), turned);
            CHECK_EQ(m.call("srlv", a, by + more), moved);
        }
    }
}

TEST_CASE(orders_and_counts) {
    Machine m(kGuest, psp32_module);
    for (const uint32_t a : kValues) {
        CHECK_EQ(m.call("seb", a, 0u), bits([&](unsigned n) { return bit(a, n < 7 ? n : 7); }));
        CHECK_EQ(m.call("seh", a, 0u), bits([&](unsigned n) { return bit(a, n < 15 ? n : 15); }));
        CHECK_EQ(m.call("wsbh", a, 0u), bits([&](unsigned n) { return bit(a, n ^ 8); }));
        CHECK_EQ(m.call("wsbw", a, 0u), bits([&](unsigned n) { return bit(a, n ^ 24); }));
        CHECK_EQ(m.call("bitrev", a, 0u), bits([&](unsigned n) { return bit(a, 31 - n); }));
        uint32_t zeros = 0, ones = 0;
        while (zeros < 32 && !bit(a, 31 - zeros)) ++zeros;
        while (ones < 32 && bit(a, 31 - ones)) ++ones;
        CHECK_EQ(m.call("clz", a, 0u), zeros);
        CHECK_EQ(m.call("clo", a, 0u), ones);
        CHECK_EQ(m.call("max_with_zero", a, 0u), bit(a, 31) ? 0u : a);
        for (const uint32_t b : kValues) {
            const int64_t x = int64_t(a) - (bit(a, 31) ? 0x100000000 : 0), y = int64_t(b) - (bit(b, 31) ? 0x100000000 : 0);
            CHECK_EQ(m.call("max", a, b), uint32_t(x > y ? x : y));
            CHECK_EQ(m.call("min", a, b), uint32_t(x < y ? x : y));
        }
    }
    CHECK_EQ(m.call("to_zero", 0xFFFFFFFFu, 1u), 0u);
}

// The product added to or taken from the 64 bits of hi and lo, which go round: by hand, 16 bits at a time
TEST_CASE(multiply_and_add) {
    Machine m(kGuest, psp32_module);
    constexpr uint32_t block = Machine::kData;
    const auto product = [](uint32_t a, uint32_t b) {                                     // without a sign
        const uint64_t low = uint64_t(a & 0xFFFF) * (b & 0xFFFF), middle = uint64_t(a >> 16) * (b & 0xFFFF), other = uint64_t(a & 0xFFFF) * (b >> 16), high = uint64_t(a >> 16) * (b >> 16);
        return low + (middle << 16) + (other << 16) + (high << 32);
    };
    for (const uint32_t a : kValues) for (const uint32_t b : kValues) for (const uint64_t before : {uint64_t(0), ~uint64_t(0), uint64_t(0x7FFFFFFFFFFFFFFF), uint64_t(0x00000001FFFFFFFF)}) {
        const uint64_t plain = product(a, b), with_signs = plain - (bit(a, 31) ? uint64_t(b) << 32 : 0) - (bit(b, 31) ? uint64_t(a) << 32 : 0);
        const struct { const char* name; uint64_t after; } rows[] = {{"madd", before + with_signs}, {"maddu", before + plain}, {"msub", before - with_signs}, {"msubu", before - plain}};
        for (const auto& r : rows) {
            m.write<uint32_t>(block, uint32_t(before >> 32));
            m.write<uint32_t>(block + 4, uint32_t(before));
            m.call(r.name, block, a, b);
            CHECK_EQ(m.read<uint32_t>(block), uint32_t(r.after >> 32));
            CHECK_EQ(m.read<uint32_t>(block + 4), uint32_t(r.after));
        }
    }
}

TEST_MAIN_BEGIN
RUN(bit_fields);
RUN(rotations_and_shifts);
RUN(orders_and_counts);
RUN(multiply_and_add);
TEST_MAIN_END
