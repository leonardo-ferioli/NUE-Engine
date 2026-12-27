// The run time of resume.hpp by hand: whose place it is, what a setjmp leaves behind, and code behind a setjmp that is entered without a longjmp.
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/x86/host_call.hpp"
#include "nue_legacy/x86/machine.hpp"
#include "nue_legacy/x86/resume.hpp"
#include "nue_test.h"

#include <memory>
#include <string>

using namespace nue::legacy::x86;

namespace {
struct Bed {
    std::unique_ptr<nue::legacy::ArenaMemory> memory = nue::legacy::ArenaMemory::create();
    FunctionTable functions;
    Machine machine;
    X86Context ctx;
    Bed() {
        memory->commit(0x800000, 0x10000, nue::legacy::kPageReadWrite);
        x86_init(ctx, memory->base(), functions, machine);
        ctx.esp.u32 = 0x80FF00;
    }
    ~Bed() { x86_forget_setjmps(ctx); }
};
}  // namespace

TEST_CASE(whose) {
    const X86Activation outer{0x1000}, inner{0x0F00};                           // two of one function; ebp is one word below where each was entered
    X86Resume e;
    e.target = 0x500;
    e.frame = 0x0FFC;
    CHECK(outer.owns(e) && !inner.owns(e));
    e.frame = 0x0EFC;
    CHECK(inner.owns(e));
    // A block that runs in the frame of `outer`, entered far below it. The function around it owns the places the block does not name.
    static constexpr uint32_t places[] = {0x700, 0x710, 0};
    const X86Activation block{0x0E00, 0x0FFC, places};
    e.frame = 0x0FFC;
    CHECK(!block.owns(e) && outer.owns(e));
    e.target = 0x710;
    CHECK(block.owns(e));
    e.frame = 0x1FFC;                                                           // the same block for another activation
    CHECK(!block.owns(e));
    e.owner = &inner;                                                           // after a setjmp nothing else counts
    e.frame = 0x0FFC;
    CHECK(inner.owns(e) && !outer.owns(e) && !block.owns(e));
}

// The place at kPlace calls setjmp again, as code in a loop does: written as the recompiler writes it. ebx counts the rounds, esi the activations that noted something.
static constexpr uint32_t kFunction = 0x2000, kPlace = 0x2010;
static const X86Activation* t_last = nullptr;
static void place(X86Context& __restrict ctx, uint8_t* base) {
    const X86Activation* const owner = x86_resumed(ctx, kPlace);
    if (!owner) return x86_enter_place(ctx, base, kPlace);
    const X86Activation& self = *owner;
    if (t_last != &self) { t_last = &self; ++ctx.esi.u32; }
    if (--ctx.ebx.u32) {
        x86_note_setjmp(ctx, kPlace, ctx.esp.u32, self);
        x86_call(ctx, base, kPlace);                                            // longjmp, which left esp alone
    }
    ctx.esp.u32 += 4;
}
static void function(X86Context& __restrict ctx, uint8_t* base) {
    const X86Activation self{ctx.esp.u32};
    const X86SetjmpScope setjmps{ctx, self};
    X86Resume resume;
    try {
        x86_note_setjmp(ctx, kPlace, ctx.esp.u32, self);
        x86_call(ctx, base, kPlace);
        return;
    } catch (const X86Resume& e) {
        if (e.target != kPlace || !self.owns(e)) throw;
        resume = e;
    }
    x86_resume(ctx, base, resume, self);
}
static void runs_into(X86Context& __restrict ctx, uint8_t* base) { place(ctx, base); return; }        // a tail call of the code behind the setjmp

TEST_CASE(one_activation) {
    Bed b;
    b.functions.set(kFunction, &function);
    b.functions.set(kPlace, &place, kFunctionResume);
    b.functions.set(0x2020, &runs_into);
    for (const uint32_t start : {kFunction, uint32_t(0x2020)}) {
        t_last = nullptr;
        b.ctx.ebx.u32 = 5000;
        b.ctx.esi.u32 = 0;
        call_guest(b.ctx, start, {});
        CHECK_EQ(b.ctx.ebx.u32, 0u);
        CHECK_EQ(b.ctx.esi.u32, 1u);                                            // every round belongs to the first activation
        CHECK_EQ(b.ctx.esp.u32, 0x80FF00u);
    }
}

TEST_CASE(over) {
    Bed b;
    b.functions.set(kPlace, &place, kFunctionResume);
    b.ctx.esp.u32 -= 4;
    const auto asks = [&](uint32_t esp) {                                       // what stopped the longjmp; empty: it was thrown
        b.ctx.esp.u32 = esp;
        try {
            x86_call(b.ctx, b.ctx.base, kPlace);
        } catch (const GuestFault& e) {
            CHECK_EQ(e.address, kPlace);
            return std::string(e.what());
        } catch (const X86Resume& e) {
            CHECK(e.owner != nullptr);
            return std::string();
        }
        return std::string("came back");
    };
    const uint32_t esp = b.ctx.esp.u32;
    {
        const X86Activation outer{esp + 0x40};
        const X86SetjmpScope of_outer{b.ctx, outer};
        x86_note_setjmp(b.ctx, kPlace, esp, outer);
        {
            const X86Activation inner{esp - 0x40};
            const X86SetjmpScope of_inner{b.ctx, inner};
            x86_note_setjmp(b.ctx, kPlace, esp - 0x80, inner);
            CHECK(asks(esp).empty());
            CHECK(asks(esp - 0x80).empty());
        }
        CHECK(asks(esp).empty());
        CHECK(asks(esp - 0x80).find("no function that is still running") != std::string::npos);
    }
    CHECK(asks(esp).find("no function that is still running") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(whose);
    RUN(one_activation);
    RUN(over);
TEST_MAIN_END
