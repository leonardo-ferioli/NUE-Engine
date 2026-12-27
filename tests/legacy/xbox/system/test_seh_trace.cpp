// Return addresses along ebp, the context of a caller, and the ways a title gives up.
#include "test_seh.hpp"

using namespace seh_test;

// What xbox_kernel_test_suite finds on a console: the registers of the call, but esp, ebp and eip as the calling function will leave them; the rest of the record untouched.
TEST_CASE(context_of_the_caller) {
    Bed b;
    X86Context& c = *b.ctx;
    const uint32_t at = b.k.allocate(sizeof(Context));
    Context& r = *b.k.ptr<Context>(at);
    std::memset(static_cast<void*>(&r), 0x5A, sizeof(r));
    x86::x86_push32(c, c.base, 0x000222AA);                                                  // who called the function
    x86::x86_push32(c, c.base, 0x00004444);                                                  // its caller's ebp
    c.ebp.u32 = c.esp.u32;
    c.eax.u32 = 0x336699CC; c.ebx.u32 = 0x11223344; c.ecx.u32 = 0x55667788; c.edx.u32 = 0x99AABBCC; c.esi.u32 = 0xDDEEFF11; c.edi.u32 = 0xDEADBEEF;
    b.call("RtlCaptureContext", {at});
    CHECK(r.Eax == 0x336699CC && r.Ebx == 0x11223344 && r.Ecx == 0x55667788 && r.Edx == 0x99AABBCC && r.Esi == 0xDDEEFF11 && r.Edi == 0xDEADBEEF);
    CHECK(r.Ebp == 0x4444 && r.Eip == 0x000222AA && r.Esp == c.ebp.u32 + 8);
    CHECK(r.SegCs == 0x5A5A0008 && r.SegSs == 0x5A5A0010 && r.EFlags == 0x202);
    CHECK(r.ContextFlags == 0x5A5A5A5A && r.FloatSave.ControlWord == 0x5A5A && r.FloatSave.Cr0NpxState == 0x5A5A5A5A);
    CHECK(c.eax.u32 == 0x336699CC && c.ebx.u32 == 0x11223344 && c.edi.u32 == 0xDEADBEEF);

    b.frame('a', Take);
    b.look = [&](ExceptionRecord& e, Context&) { CHECK(e.Code == kAccessViolation && e.Information[0] == 1 && e.Information[1] == 0); };
    CHECK_EQ(b.ends([&] { b.call("RtlCaptureContext", {0}); }), 'a');
}

// Three functions with frames, called from 20010, 20020 and 20030; the innermost calls the kernel from kBack.
struct Three : Bed {
    uint32_t outermost = 0;
    Three() {
        ctx->ebp.u32 = 0;
        for (const uint32_t from : {0x00020010u, 0x00020020u, 0x00020030u}) {
            x86::x86_push32(*ctx, ctx->base, from);
            x86::x86_push32(*ctx, ctx->base, ctx->ebp.u32);
            ctx->ebp.u32 = ctx->esp.u32;
            if (!outermost) outermost = ctx->esp.u32;
            ctx->esp.u32 -= 0x20;
        }
    }
};
TEST_CASE(frames) {
    Three b;
    const uint32_t out = b.k.allocate(64);
    const auto list = [&](uint32_t n) { std::vector<uint32_t> v; for (uint32_t i = 0; i < n; ++i) v.push_back(b.word(out + 4 * i)); return v; };
    using Words = std::vector<uint32_t>;
    CHECK_EQ(b.call("RtlWalkFrameChain", {out, 8, 0}), 4u);
    CHECK(list(5) == (Words{kBack, 0x20030, 0x20020, 0x20010, 0}));
    CHECK_EQ(b.call("RtlWalkFrameChain", {out, 2, 0}), 2u);
    CHECK_EQ(b.call("RtlWalkFrameChain", {out, 0, 0}), 0u);
    CHECK_EQ(b.call("RtlWalkFrameChain", {0, 8, 0}), 0u);                                    // it looks out for itself

    const uint32_t hash = out + 60;
    CHECK_EQ(b.call("RtlCaptureStackBackTrace", {0, 2, out, hash}), 2u);
    CHECK(list(2) == (Words{kBack, 0x20030}) && b.word(hash) == kBack + 0x20030);
    CHECK_EQ(b.call("RtlCaptureStackBackTrace", {2, 8, out, 0}), 2u);
    CHECK(list(2) == (Words{0x20020, 0x20010}));
    CHECK_EQ(b.call("RtlCaptureStackBackTrace", {4, 8, out, 0}), 0u);
    CHECK_EQ(b.call("RtlCaptureStackBackTrace", {64, 63, out, 0}), 0u);                      // too many

    b.call("RtlGetCallersAddress", {out, out + 4});
    CHECK(list(2) == (Words{0x20030, 0x20020}));
    b.call("RtlGetCallersAddress", {0, 0});

    // A thread that the kernel started: nothing is above it. A return address that points into the stack is none, and neither is a small number.
    b.word(b.outermost + 4) = x86::kReturnToHost;
    CHECK_EQ(b.call("RtlWalkFrameChain", {out, 8, 0}), 3u);
    b.word(b.outermost + 4) = b.outermost;
    CHECK_EQ(b.call("RtlWalkFrameChain", {out, 8, 0}), 3u);
    b.word(b.outermost + 4) = 0x1234;
    CHECK_EQ(b.call("RtlWalkFrameChain", {out, 8, 0}), 3u);
    // ebp is used for something else
    b.ctx->ebp.u32 = 17;
    CHECK_EQ(b.call("RtlWalkFrameChain", {out, 8, 0}), 1u);
    b.word(out + 4) = 1;
    b.call("RtlGetCallersAddress", {out, out + 4});
    CHECK(list(2) == (Words{0, 0}));
}

TEST_CASE(stops) {
    Bed b;
    const auto text = [&](const char* s) {
        const uint32_t at = b.k.allocate(uint32_t(std::strlen(s)) + 1);
        std::strcpy(b.k.ptr<char>(at), s);
        return at;
    };
    CHECK_EQ(b.ends([&] { b.call("KeBugCheckEx", {0x1234, 1, 2, 3, 0xABCD}); }), '!');
    CHECK(b.address == kBack && b.why.find("bug check 00001234 (00000001, 00000002, 00000003, 0000ABCD)") != std::string::npos && b.said("bug check 00001234"));
    CHECK_EQ(b.ends([&] { b.call("KeBugCheck", {0x55}); }), '!');
    CHECK(b.why.find("bug check 00000055 (00000000,") != std::string::npos);
    CHECK_EQ(b.ends([&] { b.call("RtlRip", {text("Player_Init"), text("track != 0"), text("no track")}); }), '!');
    CHECK(b.why.find("Player_Init: track != 0: no track") != std::string::npos);
    CHECK_EQ(b.ends([&] { b.call("RtlRip", {0, 0, text("alone")}); }), '!');
    CHECK(b.why.find("console: alone") != std::string::npos);
    CHECK_EQ(b.ends([&] { b.call("RtlAssert", {text("n < 4"), text("game.c"), 77, text("too many")}); }), '.');
    CHECK(b.said("assertion failed: n < 4 (game.c, line 77): too many"));
}

TEST_MAIN_BEGIN
    RUN(context_of_the_caller);
    RUN(frames);
    RUN(stops);
TEST_MAIN_END
