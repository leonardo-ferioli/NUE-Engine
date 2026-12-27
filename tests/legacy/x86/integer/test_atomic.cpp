// The lock forms give what the plain forms give, aligned (the host's atomic operations) and not (read and write), and two host threads lose nothing between them.
#include "ops.hpp"

#include <thread>

using namespace ops_test;

template <class T> static T get(Bed& bed, uint32_t address) { return x86_ram_load<T>(bed.base(), address); }

template <class T> static void same_as_plain() {
    constexpr uint32_t kAll = X86_ARITHMETIC;
    Bed bed(0x100), other(0x100);
    X86Context& c = bed.ctx;
    uint8_t* const base = bed.base();
    Compare compare("lock");
    for (const uint32_t place : {0x40u, 0x41u})
        for (const T a : corners<T>())
            for (const T b : corners<T>())
                for (const uint32_t before : {0u, kAll}) {
                    X86Flags f, w;
                    const auto check = [&](auto locked, auto plain) {
                        f = w = unpack(before);
                        x86_ram_store<T>(base, place, a);
                        c.eax.u32 = other.ctx.eax.u32 = 0x5A5A5A5Au;
                        locked();
                        const T want = plain();
                        compare(a, b, before, get<T>(bed, place), f, want, w);
                    };
                    check([&] { x86_lock_add<kAll, T>(f, c, base, place, b); }, [&] { return x86_add<kAll, T>(w, a, b); });
                    check([&] { x86_lock_adc<kAll, T>(f, c, base, place, b); }, [&] { return x86_adc<kAll, T>(w, a, b); });
                    check([&] { x86_lock_sub<kAll, T>(f, c, base, place, b); }, [&] { return x86_sub<kAll, T>(w, a, b); });
                    check([&] { x86_lock_sbb<kAll, T>(f, c, base, place, b); }, [&] { return x86_sbb<kAll, T>(w, a, b); });
                    check([&] { x86_lock_and<kAll, T>(f, c, base, place, b); }, [&] { return x86_logic<kAll, T>(w, T(a & b)); });
                    check([&] { x86_lock_or<kAll, T>(f, c, base, place, b); }, [&] { return x86_logic<kAll, T>(w, T(a | b)); });
                    check([&] { x86_lock_xor<kAll, T>(f, c, base, place, b); }, [&] { return x86_logic<kAll, T>(w, T(a ^ b)); });
                    check([&] { x86_lock_inc<kAll, T>(f, c, base, place); }, [&] { return x86_inc<kAll, T>(w, a); });
                    check([&] { x86_lock_dec<kAll, T>(f, c, base, place); }, [&] { return x86_dec<kAll, T>(w, a); });
                    check([&] { x86_lock_neg<kAll, T>(f, c, base, place); }, [&] { return x86_neg<kAll, T>(w, a); });
                    check([&] { x86_lock_not<T>(c, base, place); }, [&] { return T(~a); });
                    if constexpr (sizeof(T) >= 2) {
                        const uint32_t bit = b & (x86_bits<T> - 1);
                        check([&] { x86_lock_bts<kAll, T>(f, c, base, place, bit); }, [&] { return x86_bts<kAll, T>(w, a, bit); });
                        check([&] { x86_lock_btr<kAll, T>(f, c, base, place, bit); }, [&] { return x86_btr<kAll, T>(w, a, bit); });
                        check([&] { x86_lock_btc<kAll, T>(f, c, base, place, bit); }, [&] { return x86_btc<kAll, T>(w, a, bit); });
                    }
                    T old = 0;
                    check([&] { old = x86_lock_xadd<kAll, T>(f, c, base, place, b); }, [&] { return x86_add<kAll, T>(w, a, b); });
                    CHECK(old == a);
                    check([&] { old = x86_lock_xchg<T>(c, base, place, b); }, [&] { return b; });
                    CHECK(old == a);
                    // cmpxchg against another value, and against the right one
                    check([&] { x86_lock_cmpxchg<kAll, T>(f, c, base, place, b); }, [&] { return x86_cmpxchg<kAll, T>(w, other.ctx, a, b); });
                    CHECK(c.eax.u32 == other.ctx.eax.u32 && x86_accumulator<T>(c) == a);                   // it ends as the destination was, in both cases
                    check([&] { x86_set_accumulator<T>(c, a); x86_lock_cmpxchg<kAll, T>(f, c, base, place, b); }, [&] { x86_sub<kAll, T>(w, a, a); return b; });
                }
}
TEST_CASE(forms) { same_as_plain<uint8_t>(); same_as_plain<uint16_t>(); same_as_plain<uint32_t>(); }

template <bool Lock> static void eight_bytes(uint32_t place) {
    Bed bed(0x100);
    X86Context& c = bed.ctx;
    x86_ram_store<uint64_t>(bed.base(), place, 0x1122334455667788ull);
    c.edx.u32 = 0x11223344; c.eax.u32 = 0x55667789; c.ecx.u32 = 0xAAAAAAAA; c.ebx.u32 = 0xBBBBBBBB;
    X86Flags f = unpack(X86_ARITHMETIC);
    x86_cmpxchg8b<X86_ARITHMETIC, Lock>(f, c, bed.base(), place);                          // one bit differs: loaded, not stored
    CHECK(pack(f) == (X86_ARITHMETIC & ~X86_ZF) && c.edx.u32 == 0x11223344 && c.eax.u32 == 0x55667788);
    CHECK(get<uint64_t>(bed, place) == 0x1122334455667788ull);
    f = {};
    x86_cmpxchg8b<X86_ARITHMETIC, Lock>(f, c, bed.base(), place);
    CHECK(pack(f) == X86_ZF && c.edx.u32 == 0x11223344 && c.eax.u32 == 0x55667788);
    CHECK(get<uint64_t>(bed, place) == 0xAAAAAAAABBBBBBBBull);
}
TEST_CASE(wide) { eight_bytes<true>(0x40); eight_bytes<true>(0x44); eight_bytes<false>(0x40); }

// Two host threads over one word, each with a processor of its own.
TEST_CASE(threads) {
    std::vector<uint64_t> memory(8);
    uint8_t* const base = reinterpret_cast<uint8_t*>(memory.data());
    constexpr int kRounds = 20000;
    const auto work = [&] {
        Bed bed(1);
        X86Context& c = bed.ctx;
        X86Flags f;
        for (int n = 0; n < kRounds; ++n) {
            x86_lock_inc<X86_ARITHMETIC, uint32_t>(f, c, base, 0);
            x86_lock_xadd<X86_ARITHMETIC, uint32_t>(f, c, base, 4, 3);
            c.eax.u32 = x86_ram_load<uint32_t>(base, 8);
            do x86_lock_cmpxchg<X86_ARITHMETIC, uint32_t>(f, c, base, 8, c.eax.u32 + 1); while (!f.zf);
            c.eax.u32 = c.edx.u32 = 0;
            do {
                const uint64_t next = (uint64_t(c.edx.u32) << 32 | c.eax.u32) + 0x100000001ull;
                c.ebx.u32 = uint32_t(next); c.ecx.u32 = uint32_t(next >> 32);
                x86_cmpxchg8b<X86_ARITHMETIC, true>(f, c, base, 16);
            } while (!f.zf);
        }
    };
    std::thread one(work), two(work);
    one.join();
    two.join();
    CHECK_EQ(x86_ram_load<uint32_t>(base, 0), 2u * kRounds);
    CHECK_EQ(x86_ram_load<uint32_t>(base, 4), 6u * kRounds);
    CHECK_EQ(x86_ram_load<uint32_t>(base, 8), 2u * kRounds);
    CHECK(x86_ram_load<uint64_t>(base, 16) == 0x100000001ull * 2 * kRounds);
}

TEST_MAIN_BEGIN
    RUN(forms);
    RUN(wide);
    RUN(threads);
TEST_MAIN_END
