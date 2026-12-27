// The string instructions against a processor of a few lines that moves one element after the other: every overlap, both directions, all sizes. And the counters after
// a search, which are what code reads.
#include "ops.hpp"

using namespace ops_test;

template <class T> static T at(const std::vector<uint8_t>& memory, uint32_t address) { T v; std::memcpy(&v, memory.data() + address, sizeof(T)); return v; }
template <class T> static void put(std::vector<uint8_t>& memory, uint32_t address, T v) { std::memcpy(memory.data() + address, &v, sizeof(T)); }

static void fill(std::vector<uint8_t>& memory) { for (size_t n = 0; n < memory.size(); ++n) memory[n] = uint8_t(n * 7 + n / 31); }

template <class T> static void moves() {
    int wrong = 0;
    for (const bool down : {false, true})
        for (int apart = -40; apart <= 40; ++apart)
            for (uint32_t count = 0; count <= 12; ++count) {
                Bed bed(0x400);
                fill(bed.memory);
                std::vector<uint8_t> want = bed.memory;
                const uint32_t from = 0x200, to = uint32_t(0x200 + apart), step = down ? 0u - uint32_t(sizeof(T)) : uint32_t(sizeof(T));
                bed.ctx.esi.u32 = from - 0x100;                                                    // with a segment, 0x100
                bed.ctx.edi.u32 = to;
                bed.ctx.ecx.u32 = count;
                bed.ctx.eflags = down ? X86_DF : 0;
                for (uint32_t n = 0; n < count; ++n) put<T>(want, to + n * step, at<T>(want, from + n * step));
                x86_rep_movs<T, 32>(bed.ctx, bed.base(), 0x100);
                wrong += bed.memory != want || bed.ctx.ecx.u32 != 0 || bed.ctx.esi.u32 != from - 0x100 + count * step || bed.ctx.edi.u32 != to + count * step;
            }
    CHECK_EQ(wrong, 0);
    Bed bed(0x400);                                                                                // one element, and the same through 16-bit registers
    fill(bed.memory);
    bed.ctx.esi.u32 = 0xABCD0010; bed.ctx.edi.u32 = 0x12340080; bed.ctx.ecx.u32 = 0x56780003;
    const T first = at<T>(bed.memory, 0x10);
    x86_movs<T, 16>(bed.ctx, bed.base(), 0);
    CHECK(at<T>(bed.memory, 0x80) == first && bed.ctx.esi.u32 == 0xABCD0010 + sizeof(T) && bed.ctx.edi.u32 == 0x12340080 + sizeof(T));
    x86_rep_movs<T, 16>(bed.ctx, bed.base(), 0);
    CHECK(bed.ctx.ecx.u32 == 0x56780000 && bed.ctx.esi.u32 == 0xABCD0010 + 4 * sizeof(T) && at<T>(bed.memory, 0x80 + 3 * sizeof(T)) == at<T>(bed.memory, 0x10 + 3 * sizeof(T)));
}

template <class T> static void stores_and_loads() {
    int wrong = 0;
    for (const bool down : {false, true})
        for (uint32_t count = 0; count <= 9; ++count) {
            Bed bed(0x200);
            fill(bed.memory);
            std::vector<uint8_t> want = bed.memory;
            const uint32_t step = down ? 0u - uint32_t(sizeof(T)) : uint32_t(sizeof(T));
            bed.ctx.eax.u32 = 0x89ABCDEF;
            bed.ctx.edi.u32 = 0x101;
            bed.ctx.ecx.u32 = count;
            bed.ctx.eflags = down ? X86_DF : 0;
            for (uint32_t n = 0; n < count; ++n) for (uint32_t b = 0; b < sizeof(T); ++b) want[0x101 + n * step + b] = uint8_t(0x89ABCDEF >> 8 * b);
            x86_rep_stos<T, 32>(bed.ctx, bed.base());
            wrong += bed.memory != want || bed.ctx.ecx.u32 != 0 || bed.ctx.edi.u32 != 0x101 + count * step;
            bed.ctx.esi.u32 = 0x40;
            bed.ctx.ecx.u32 = count;
            x86_rep_lods<T, 32>(bed.ctx, bed.base(), 0x20);
            const T last = count ? at<T>(bed.memory, 0x60 + (count - 1) * step) : T(0x89ABCDEF);
            wrong += T(bed.ctx.eax.u32) != last || (bed.ctx.eax.u32 ^ 0x89ABCDEF) >> 8 * (sizeof(T) - 1) >> 8 != 0 || bed.ctx.esi.u32 != 0x40 + count * step;
        }
    CHECK_EQ(wrong, 0);
}

template <class T, bool While> static void searches() {
    int wrong = 0;
    for (const bool down : {false, true})
        for (uint32_t count = 0; count <= 6; ++count)
            for (uint32_t different = 0; different <= 7; ++different) {                            // cmps: the element where the two begin to differ (or to agree)
                Bed bed(0x200);
                const uint32_t step = down ? 0u - uint32_t(sizeof(T)) : uint32_t(sizeof(T)), first = 0x80, second = 0x140;
                for (uint32_t n = 0; n < 8; ++n) {
                    const T a = T(0x1010101 * (n + 1)), b = (n == different) == While ? T(a + 1) : a;
                    put<T>(bed.memory, first + n * step, a);
                    put<T>(bed.memory, second + n * step, b);
                }
                bed.ctx.esi.u32 = first; bed.ctx.edi.u32 = second; bed.ctx.ecx.u32 = count;
                bed.ctx.eflags = down ? X86_DF : 0;
                X86Flags f = unpack(X86_CF | X86_OF | X86_PF), w = f;
                const uint32_t done = different < count ? different + 1 : count;
                if (done) x86_sub<X86_ARITHMETIC, T>(w, at<T>(bed.memory, first + (done - 1) * step), at<T>(bed.memory, second + (done - 1) * step));
                x86_rep_cmps<X86_ARITHMETIC, T, While, 32>(f, bed.ctx, bed.base(), 0);
                wrong += pack(f) != pack(w) || bed.ctx.ecx.u32 != count - done || bed.ctx.esi.u32 != first + done * step || bed.ctx.edi.u32 != second + done * step;
                // scas over the same: the accumulator equals the searched element only (repne), or all others (repe)
                const T key = T(0x77777777);
                for (uint32_t n = 0; n < 8; ++n) put<T>(bed.memory, second + n * step, (n == different) == While ? T(key + 1) : key);
                bed.ctx.eax.u32 = key; bed.ctx.edi.u32 = second; bed.ctx.ecx.u32 = count;
                f = w = unpack(X86_CF | X86_OF | X86_PF);
                if (done) x86_sub<X86_ARITHMETIC, T>(w, key, at<T>(bed.memory, second + (done - 1) * step));
                x86_rep_scas<X86_ARITHMETIC, T, While, 32>(f, bed.ctx, bed.base());
                wrong += pack(f) != pack(w) || bed.ctx.ecx.u32 != count - done || bed.ctx.edi.u32 != second + done * step;
            }
    CHECK_EQ(wrong, 0);
}

TEST_CASE(move) { moves<uint8_t>(); moves<uint16_t>(); moves<uint32_t>(); }
TEST_CASE(store) { stores_and_loads<uint8_t>(); stores_and_loads<uint16_t>(); stores_and_loads<uint32_t>(); }
TEST_CASE(search) {
    searches<uint8_t, true>(); searches<uint16_t, true>(); searches<uint32_t, true>();
    searches<uint8_t, false>(); searches<uint16_t, false>(); searches<uint32_t, false>();
    // strlen as compilers write it: ecx -1, and the length is what is missing from it
    Bed bed;
    std::memcpy(bed.base() + 0x100, "eleven char", 12);
    bed.ctx.edi.u32 = 0x100; bed.ctx.ecx.u32 = 0xFFFFFFFF;
    X86Flags f;
    x86_rep_scas<X86_ARITHMETIC, uint8_t, false, 32>(f, bed.ctx, bed.base());
    CHECK_EQ(~bed.ctx.ecx.u32 - 1, 11u);
    CHECK_EQ(f.zf, 1u);
}

// ins and outs: the port and the size reach the machine, element after element.
struct Ports final : Machine {
    uint32_t next = 0x11223344, sum = 0, last_port = 0, last_bytes = 0;
    uint32_t port_in(X86Context&, uint32_t port, uint32_t bytes) override { last_port = port; last_bytes = bytes; return next += 0x01010101; }
    void port_out(X86Context&, uint32_t port, uint32_t bytes, uint32_t v) override { last_port = port; last_bytes = bytes; sum += v; }
};
TEST_CASE(ports) {
    Ports machine;
    Bed bed(0x200, &machine);
    bed.ctx.edx.u32 = 0xFFFF03F8;
    bed.ctx.edi.u32 = 0x40; bed.ctx.ecx.u32 = 3;
    x86_rep_ins<uint16_t, 32>(bed.ctx, bed.base());
    CHECK(at<uint16_t>(bed.memory, 0x40) == 0x3445 && at<uint16_t>(bed.memory, 0x44) == 0x3647 && at<uint16_t>(bed.memory, 0x46) == 0);
    CHECK(machine.last_port == 0x3F8 && machine.last_bytes == 2 && bed.ctx.edi.u32 == 0x46 && bed.ctx.ecx.u32 == 0);
    bed.ctx.esi.u32 = 0x44; bed.ctx.ecx.u32 = 3; bed.ctx.eflags = X86_DF;
    x86_rep_outs<uint16_t, 32>(bed.ctx, bed.base(), 0);
    CHECK_EQ(machine.sum, 0x3445u + 0x3546u + 0x3647u);
    CHECK_EQ(bed.ctx.esi.u32, 0x3Eu);
}

TEST_MAIN_BEGIN
    RUN(move);
    RUN(store);
    RUN(search);
    RUN(ports);
TEST_MAIN_END
