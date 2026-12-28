// For the tests that put a few instructions into memory themselves: a processor of each kind with 1 MiB of memory at 0x00100000 (tests/legacy/arm/a32/landing/hand.hpp), the interpreter
// as `miss`, and nothing translated but what a test writes by hand.
#pragma once
#include "a32/landing/hand.hpp"
#include "a32_asm.hpp"

#include "nue_legacy/arm_interp/interp.hpp"

#include <functional>

namespace interp_test {

using namespace hand;
using namespace arm_test;

inline constexpr uint32_t kCode = kRam + 0x1000, kData = kRam + 0x80000;

struct Stopped { int times = 0; A32Stop why = A32Stop::NoFunction; uint32_t address = 0, what = 0; };

struct Guest : Machine {
    const Isa isa;
    uint8_t* const base;                                        // of the ARM11, whose memory is flat. The others have pages
    explicit Guest(Isa which, uint32_t depth = 1u << 16)
        : Machine(depth), isa(which), base(which == Isa::V6K ? reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(ram.data()) - kRam) : nullptr) {
        host.miss = isa == Isa::V4T ? &a32_interpret_miss<Isa::V4T> : isa == Isa::V5TE ? &a32_interpret_miss<Isa::V5TE> : &a32_interpret_miss<Isa::V6K>;
        host.stop = [](A32Context& g, A32Stop why, uint32_t address, uint32_t what) {
            last = {last.times + 1, why, address, what};
            a32_leave(g);
        };
        last = {};
    }
    static inline Stopped last;                                 // what the guest stopped at

    // Assembles at kCode, or elsewhere, and gives the labels back.
    A32Asm put(const std::function<void(A32Asm&)>& write, uint32_t at = kCode) {
        A32Asm a(at);
        write(a);
        const std::vector<uint8_t> bytes = a.finish();
        std::copy(bytes.begin(), bytes.end(), ram.begin() + std::ptrdiff_t(at - kRam));
        return a;
    }
    uint32_t call(uint32_t key, std::initializer_list<uint32_t> arguments = {}) {
        c.r[13] = kStackTop;
        const uint32_t answer = a32_call(c, base, key, arguments);
        CHECK(c.depth == 0 && c.leaving == 0 && c.r[13] == kStackTop);
        return answer;
    }
    void set_word(uint32_t address, uint32_t v) { std::memcpy(ram.data() + (address - kRam), &v, 4); }
};

// Branches in ARM state to a place without a label.
inline void bl_to(A32Asm& a, uint32_t to) { a.word(0xEB000000 | ((to - a.here() - 8) >> 2 & 0xFFFFFF)); }
inline void b_to(A32Asm& a, uint32_t to) { a.word(0xEA000000 | ((to - a.here() - 8) >> 2 & 0xFFFFFF)); }

}  // namespace interp_test
