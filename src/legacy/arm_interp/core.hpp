// The processor of the interpreter: one instruction at a time on the context of recompiled code. A template on architecture and memory, as memory.h is; v4t.cpp, v5te.cpp and
// v6k.cpp make the ones that exist. The groups of instructions have a header each, arm.hpp and thumb.hpp decode, run.hpp is the way through the program.
//
// The decoder is switches over the bits and shares nothing with the recompiler's table: where both read a word the same way, two people have read the manual. The arithmetic is
// alu.h, media.h and vfp.h, which have tests of their own against others.
//
// After ndskit's runtime/interp.cpp, https://github.com/vs-sr-dev/ndskit, commit 3d7135b4730f (MIT, Copyright (c) 2026 Samuele Voltan; licenses/ndskit-MIT.txt): the order in which
// both states are taken apart, and that an interpreted function calls recompiled ones. Changed: every call leaves a frame and takes none of the host's stack, three architectures,
// two kinds of memory, costs, the ARMv6 and VFP; what the ARM7TDMI does where the manual leaves it open.
#pragma once
#include "nue_legacy/arm_interp/interp.hpp"

// The functions of code.h that are no macros (a32_enter, a32_back, a32_key) are the protocol of calls, and there must be one of it. The header wants a program's configuration first;
// its macros, which are what that is for, are not used here.
#ifndef A32_ARCH
#define A32_ARCH 6
#define A32_MODEL Flat
#endif
#include "nue_legacy/arm/a32/code.h"

#include <array>
#include <bit>

namespace nue::legacy::arm::interp {

// What an instruction did to the way through the program.
enum class Go : uint8_t {
    On,         // to the next one
    Near,       // to `to_`, by a branch or by an address made from pc: it is part of the same code
    Far,        // to `to_`, by a register or a word of memory: a return, a jump through a pointer, longjmp
    Call,       // to `to_`, and back to `back_`
    Svc,        // a system call with the number `to_`
    Left,       // the guest is where c.r[15] says: the return from an exception, a stop
    Poll,       // no instruction: the budget is spent
};

// The operations of data processing, in the order of the encoding.
enum class Op : uint32_t { And, Eor, Sub, Rsb, Add, Adc, Sbc, Rsc, Tst, Teq, Cmp, Cmn, Orr, Mov, Bic, Mvn };

// For each condition the combinations of the flags in which it holds, a bit each. N is the highest bit of the combination's number, V the lowest.
constexpr std::array<uint16_t, 16> combinations() {
    std::array<uint16_t, 16> all{};
    for (uint32_t flags = 0; flags < 16; ++flags) {
        const bool n = flags & 8, z = flags & 4, c = flags & 2, v = flags & 1;
        const bool holds[16] = {z, !z, c, !c, n, !n, v, !v, c && !z, !c || z, n == v, n != v, !z && n == v, z || n != v, true, false};
        for (uint32_t cond = 0; cond < 16; ++cond) if (holds[cond]) all[cond] = uint16_t(all[cond] | 1u << flags);
    }
    return all;
}
inline constexpr std::array<uint16_t, 16> kHolds = combinations();

template <int kArch, A32Memory kModel> class Core {
public:
    Core(A32Context& context, uint8_t* arena, const A32InterpCosts* costs) : c(context), base(arena), costs_(costs) {}
    // From `key` until the guest is somebody else's business; c.r[15] says where it is then. How many instructions that took.
    uint64_t run(uint32_t key);

private:
    // From the ARMv5 on, words that the manual leaves open stop, as in the recompiler: nobody has recorded what the processors do. Of the ARM7TDMI it is recorded, and done.
    static constexpr bool kStrict = kArch > 4;

    // ---- where the guest is
    uint32_t key() const { return pc_ | uint32_t(thumb_); }
    uint32_t next() const { return (pc_ + (thumb_ ? 2 : 4)) | uint32_t(thumb_); }
    uint32_t reg(uint32_t n, uint32_t ahead) const { return n == 15 ? pc_ + ahead : c.r[n]; }              // pc reads 8 further, or 4 in Thumb state, or what the instruction says
    bool holds(uint32_t cond) const { return kHolds[cond] >> (c.n << 3 | c.z << 2 | c.c << 1 | c.v) & 1; }

    // ---- run.hpp. A guest function that somebody calls from here lies on the host's stack above run(), which therefore stays small: whatever may start one goes through it, and the
    // instructions are worked off in a function of their own
    [[gnu::noinline]] Go arm_stretch(bool charged);
    [[gnu::noinline]] Go thumb_stretch(bool charged);
    bool branch_here();
    A32Function covered(uint32_t key);
    bool top_waits(uint32_t key, uint32_t sp) const { return c.depth && c.frames[c.depth - 1].key == key && c.frames[c.depth - 1].sp == sp; }
    bool at(uint32_t key);
    bool call(uint32_t key, uint32_t back);
    bool land();
    bool settle(uint32_t key, uint32_t sp);

    // ---- the two states
    [[gnu::always_inline]] Go arm(uint32_t w);                  // arm.hpp
    [[gnu::noinline]] Go unconditional(uint32_t w);
    [[gnu::always_inline]] Go thumb(uint32_t h);                // thumb.hpp
    Go thumb_alu(uint32_t h);
    Go thumb_high(uint32_t h);
    [[gnu::noinline]] Go thumb_more(uint32_t h);

    // ---- the groups
    static uint32_t shift_by(uint32_t type, uint32_t v, uint32_t n, uint32_t& carry);                       // data.hpp
    uint32_t shifted(uint32_t w, uint32_t& carry) const;
    uint32_t logical(uint32_t r, uint32_t carry, bool sets);
    uint32_t compute(Op op, uint32_t a, uint32_t b, uint32_t carry, bool sets);
    Go data(uint32_t w);
    [[gnu::noinline]] Go multiply(uint32_t w);                  // multiply.hpp
    [[gnu::noinline]] Go halves(uint32_t w);
    [[gnu::noinline]] Go saturate(uint32_t w);
    Go single(uint32_t w);                                      // memory.hpp
    [[gnu::noinline]] Go extra(uint32_t w);
    [[gnu::noinline]] Go swap(uint32_t w);
    [[gnu::noinline]] Go block(uint32_t w, bool load, uint32_t n, uint32_t list, bool pre, bool up, bool moves, bool user);
    [[gnu::noinline]] Go status(uint32_t w);                    // system.hpp
    [[gnu::noinline]] Go status_constant(uint32_t w);
    Go write_status(uint32_t w, uint32_t value);
    [[gnu::noinline]] Go coprocessor(uint32_t w);
    Go state_change(uint32_t clear, uint32_t set);
    [[gnu::noinline]] Go big_endian(uint32_t w);
    [[gnu::noinline]] Go processor(uint32_t w);
    [[gnu::noinline]] Go exclusive(uint32_t w);                 // media.hpp
    [[gnu::noinline]] Go media(uint32_t w);
    Go parallel(uint32_t w);
    Go parts(uint32_t w);
    Go products(uint32_t w);
    [[gnu::noinline]] Go vfp_data(uint32_t w);                  // vfp.hpp
    [[gnu::noinline]] Go vfp_extension(uint32_t w);
    [[gnu::noinline]] Go vfp_transfer(uint32_t w);
    [[gnu::noinline]] Go vfp_memory(uint32_t w);
    template <A32Vfp op> Go vfp_operation(uint32_t w, bool one);

    // ---- what ends an instruction
    // Into pc by a register, from memory or from the arithmetic unit. `to`: a key. An ARMv4 calls through a pointer with `mov lr, pc` before the jump: then lr is the next instruction.
    Go goes(uint32_t to, bool near_by) {
        to_ = to;
        if (c.r[14] == next()) { back_ = c.r[14]; return Go::Call; }
        return near_by ? Go::Near : Go::Far;
    }
    // What a load into pc goes to: from the ARMv5 on bit 0 is the state, before it the state stays.
    uint32_t loaded_key(uint32_t v) const { return kStrict ? a32_key(v) : thumb_ ? v | 1 : v & ~3u; }
    [[gnu::noinline]] Go stops(A32Stop why, uint32_t what) {
        c.r[15] = key();
        c.host->stop(c, why, pc_, what);                        // it does not come back, or has said in c.r[15] where the guest goes on
        return Go::Left;
    }
    Go undefined(uint32_t word) { return stops(A32Stop::Undefined, word); }

    // ---- memory
    uint32_t ldr(uint32_t a) { return a32_ldr<kModel, kArch>(c, base, a); }
    uint32_t ld32(uint32_t a) { return a32_ld32<kModel>(c, base, a); }
    void st32(uint32_t a, uint32_t v) { a32_st32<kModel>(c, base, a, v); }

    // ---- time. The fetch in sequence is taken before an instruction runs (run.hpp), and what more it costs here
    void spend(int32_t cycles) { c.budget -= cycles; }
    int32_t fetch_out() const { return (thumb_ ? costs_->thumb_n : costs_->arm_n)[pc_ >> 24]; }             // out of sequence
    void time_load(uint32_t a, bool word) { if (costs_) spend(costs_->internal + (word ? costs_->word_n : costs_->half_n)[a >> 24]); }
    void time_store(uint32_t a, bool word) { if (costs_) spend(fetch_out() - cost_ + (word ? costs_->word_n : costs_->half_n)[a >> 24]); }
    void time_words(uint32_t a, uint32_t further) { if (costs_) spend(int32_t(further) * costs_->word_s[a >> 24]); }
    void time_internal(int32_t times) { if (costs_) spend(times * costs_->internal); }
    void time_multiply(int32_t more) { if (costs_) spend((costs_->multiply + more) * costs_->internal); }
    void time_branch() { if (costs_) spend(cost_ + fetch_out()); }                                          // the pipeline is filled anew

    A32Context& c;
    uint8_t* const base;
    const A32InterpCosts* const costs_;
    uint64_t count_ = 0;
    uint32_t pc_ = 0;                                           // the instruction that runs
    uint32_t to_ = 0, back_ = 0;                                // of Go
    uint32_t size_ = 2;                                         // of the Thumb instruction: 4 for both halves of a bl
    int32_t cost_ = 1;                                          // of a fetch in sequence, where pc_ is
    uint32_t floor_ = 0;                                        // the calls below this one belong to others
    bool thumb_ = false;
    // Keys that no function has, so that a loop does not ask the table at every turn. Each is asked for again after a while, and all of them after everything that may bring functions:
    // an old answer only means that code is interpreted a little longer.
    struct Stranger { uint32_t key, left; };
    static constexpr uint32_t kStrangers = 16, kAskAgain = 255;
    std::array<Stranger, kStrangers> strangers_{};
};

}  // namespace nue::legacy::arm::interp
