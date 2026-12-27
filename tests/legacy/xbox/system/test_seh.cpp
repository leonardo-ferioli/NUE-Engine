// The walk of fs:[0]: who is asked, in which order, with what, and what becomes of each answer.
#include "test_seh.hpp"

using namespace seh_test;

static constexpr uint32_t kCode = 0xE0000001;

// The handlers are asked from the inside out. The one that takes it unwinds what lies below itself and gets the value; its own frame is the head then.
TEST_CASE(taken) {
    Bed b;
    b.frame('a', Take);
    const uint32_t taker = b.frame('b', Take);
    b.frame('c', Search);
    b.frame('d', Search);
    b.ctx->ebx.u32 = b.ctx->esi.u32 = b.ctx->edi.u32 = 1;
    CHECK_EQ(b.raise(kCode), 'b');
    CHECK(same(b.seen, {{'d', kCode, 0}, {'c', kCode, 0}, {'b', kCode, 0}, {'d', kCode, 2}, {'c', kCode, 2}}));
    CHECK_EQ(b.value, 0x77u);
    CHECK_EQ(b.head(), taker);
    CHECK(b.ctx->ebx.u32 != 1 && b.ctx->esi.u32 != 1 && b.ctx->edi.u32 != 1);                // the console destroys them, so a title must not be told otherwise
}

// What a handler gets: the title's own record with the address filled in, and the registers as they are when the call has returned.
TEST_CASE(arguments) {
    Bed b;
    b.frame('a', Take);
    X86Context& c = *b.ctx;
    const uint32_t record = b.record(kCxxThrow, kNoncontinuable, {0x19930520, 0xAA, 0xBB}), esp = c.esp.u32, frame = b.head();
    c.eax.u32 = 1; c.ecx.u32 = 2; c.edx.u32 = 3; c.ebx.u32 = 4; c.ebp.u32 = 5; c.esi.u32 = 6; c.edi.u32 = 7;
    c.eflags |= x86::X86_DF | x86::X86_CF;
    x86::x87_push(c, 1.5);
    c.xmm[3].u[2] = 0x12345678;
    int asked = 0;
    b.look = [&](ExceptionRecord& r, Context& x) {
        ++asked;
        CHECK_EQ(reinterpret_cast<uint8_t*>(&r) - c.base, ptrdiff_t(record));
        CHECK(r.Code == kCxxThrow && r.Flags == kNoncontinuable && r.Address == kBack && r.Parameters == 3 && r.Information[1] == 0xAA && r.Information[2] == 0xBB);
        CHECK(x.Eax == 1 && x.Ecx == 2 && x.Edx == 3 && x.Ebx == 4 && x.Ebp == 5 && x.Esi == 6 && x.Edi == 7);
        CHECK(x.Eip == kBack && x.Esp == esp && x.SegCs == 8 && x.SegSs == 0x10);
        CHECK((x.EFlags & (x86::X86_DF | x86::X86_CF | x86::X86_IF)) == (x86::X86_DF | x86::X86_CF | x86::X86_IF));
        CHECK_EQ(x.ContextFlags, 0x1002Bu);
        CHECK(x.FloatSave.ControlWord == 0x027F && x.FloatSave.MxCsr == 0x1F80 && x.FloatSave.TagWord == 0x80);
        uint64_t significand;
        std::memcpy(&significand, x.FloatSave.Registers, 8);
        CHECK_EQ(significand, 0xC000000000000000ull);                                        // 1.5
        uint32_t lane;
        std::memcpy(&lane, x.FloatSave.Xmm + 3 * 16 + 8, 4);
        CHECK_EQ(lane, 0x12345678u);
    };
    CHECK_EQ(b.ends([&] { b.call("RtlRaiseException", {record}); }), 'a');
    CHECK_EQ(asked, 1);
    CHECK_EQ(b.head(), frame);
}

// "Continue": the title goes on behind its call with the registers of the context, and the chain is as it was.
TEST_CASE(continued) {
    Bed b;
    b.frame('a', Take);
    b.frame('b', Repair);
    const uint32_t head = b.frame('c', Search), esp = b.ctx->esp.u32;
    x86::x87_push(*b.ctx, 1.0);
    b.repair = [](Context& c) {
        c.Eax = 0x1234; c.Ebx = 0x5678; c.Ebp = 0x9ABC; c.EFlags |= x86::X86_ZF;
        c.FloatSave.Registers[7] = 0xC0;                                                     // 1.0 becomes 1.5
        const float two = 2;
        std::memcpy(c.FloatSave.Xmm, &two, 4);
    };
    b.ctx->ecx.u32 = 99;
    CHECK_EQ(b.raise(kCode), '.');
    CHECK(same(b.seen, {{'c', kCode, 0}, {'b', kCode, 0}}));
    const X86Context& c = *b.ctx;
    CHECK(c.eax.u32 == 0x1234 && c.ebx.u32 == 0x5678 && c.ebp.u32 == 0x9ABC && c.ecx.u32 == 99 && c.esp.u32 == esp);
    CHECK((c.eflags & x86::X86_ZF) && x86::x87_get(c, 0) == 1.5 && c.xmm[0].f[0] == 2);
    CHECK_EQ(b.head(), head);

    // A group that the context no longer claims to have keeps its registers.
    b.repair = [](Context& c) { c.Eax = 1; c.Ebp = 2; c.Eip = 3; c.ContextFlags = 0x10000 | kContextInteger; };
    CHECK_EQ(b.raise(kCode), '.');
    CHECK(c.eax.u32 == 1 && c.ebp.u32 == 0x9ABC && c.esp.u32 == esp);

    // With another stack pointer: what a function does that takes its arguments away itself.
    b.repair = [](Context& c) { c.Esp += 16; };
    const uint32_t record = b.record(kCode);
    x86::x86_push32(*b.ctx, b.ctx->base, record);
    x86::x86_push32(*b.ctx, b.ctx->base, kBack);
    x86::x86_call(*b.ctx, b.ctx->base, b.bridge.exports().address(302));
    CHECK_EQ(b.ctx->esp.u32, esp + 16);
}

// ExRaiseException tells the same without the floating-point unit.
TEST_CASE(raised_by_ex) {
    Bed b;
    b.frame('a', Continue);
    x86::x87_push(*b.ctx, 1.5);
    b.look = [](ExceptionRecord& r, Context& c) {
        CHECK(r.Address == kBack && c.ContextFlags == 0x10007 && c.Eip == kBack);
        CHECK(c.FloatSave.ControlWord == 0 && c.FloatSave.Registers[7] == 0);
    };
    CHECK_EQ(b.ends([&] { b.call("ExRaiseException", {b.record(kCode)}); }), '.');
    CHECK(x86::x87_get(*b.ctx, 0) == 1.5);
    CHECK_EQ(b.seen.size(), size_t(1));
}

// A status cannot be continued: whoever says so raises another exception, which has the first one in its record.
TEST_CASE(noncontinuable) {
    for (const char* name : {"RtlRaiseStatus", "ExRaiseStatus"}) {
        Bed b;
        b.frame('a', Take);
        const uint32_t second = b.frame('b', Continue);
        std::vector<uint32_t> because;
        b.look = [&](ExceptionRecord& r, Context&) {
            because.push_back(r.Record ? b.k.ptr<ExceptionRecord>(r.Record)->Code : 0);
            CHECK(r.Address == kBack && r.Parameters == 0);
            if (because.size() == 2) b.act(second, Search);
        };
        CHECK_EQ(b.ends([&] { b.call(name, {0xC0000017}); }), 'a');
        CHECK(same(b.seen, {{'b', 0xC0000017, 1}, {'b', kNoncontinuableException, 1}, {'a', kNoncontinuableException, 1}, {'b', kNoncontinuableException, 3}}));
        CHECK(because == (std::vector<uint32_t>{0, 0xC0000017, 0xC0000017}));
    }
}

TEST_CASE(no_answer) {
    Bed b;
    b.frame('a', Take);
    const uint32_t second = b.frame('b', Nonsense);
    b.look = [&](ExceptionRecord& r, Context&) { if (r.Code != kCode) b.act(second, Search); };
    CHECK_EQ(b.raise(kCode), 'a');
    CHECK(same(b.seen, {{'b', kCode, 0}, {'b', kInvalidDisposition, 1}, {'a', kInvalidDisposition, 1}, {'b', kInvalidDisposition, 3}}));
}

// An exception inside a handler. The frames that were asked about the first one are asked about the second with a flag that says so, the others without it.
TEST_CASE(nested) {
    Bed b;
    b.frame('a', Take);
    b.frame('b', RaiseAnother);
    b.frame('c', Search);
    CHECK_EQ(b.raise(kCode), 'a');
    constexpr uint32_t kOther = 0xE0000055;
    CHECK(same(b.seen, {{'c', kCode, 0}, {'b', kCode, 0},
                        {'c', kOther, 0x10}, {'b', kOther, 0x10}, {'a', kOther, 0},
                        {'c', kOther, 2}, {'b', kOther, 2}}));
}

// An exception in a handler that is unwinding, as a throw in a __finally block. The new unwind comes upon the old one and does not run that handler a second time.
TEST_CASE(collided) {
    Bed b;
    b.frame('a', Take);
    const uint32_t first = b.frame('b', Take);
    b.frame('c', RaiseInUnwind);
    b.frame('d', Search);
    b.look = [&](ExceptionRecord& r, Context&) { if (r.Code == 0xE0000099) b.act(first, Search); };
    CHECK_EQ(b.raise(kCode), 'a');
    constexpr uint32_t kOther = 0xE0000099;
    CHECK(same(b.seen, {{'d', kCode, 0}, {'c', kCode, 0}, {'b', kCode, 0}, {'d', kCode, 2}, {'c', kCode, 2},
                        {'c', kOther, 0}, {'b', kOther, 0}, {'a', kOther, 0}, {'b', kOther, 2}}));
}

// Frames that are none. The walk that asks gives up and says so in the record; the one that unwinds raises.
TEST_CASE(bad_frames) {
    Bed b;
    const uint32_t outer = b.frame('a', Take), inner = b.frame('b', Search);
    for (const uint32_t bad : {inner + 2, 0u, 0x00400000u, b.k.ptr<Kpcr>(b.ctx->fs_base)->StackBase - 4}) {
        b.seen.clear();
        b.word(inner) = bad;
        CHECK_EQ(b.raise(kCode), '!');
        CHECK(same(b.seen, {{'b', kCode, 0}}));
        CHECK(b.why.find("leaves the thread's stack") != std::string::npos && b.said("which is not on the stack"));
        b.head() = inner;
    }
    b.word(inner) = outer + 2;
    CHECK_EQ(b.ends([&] { b.call("RtlUnwind", {kNoFrame, 0, 0, 0}); }), '!');
    CHECK(b.why.find("C0000028") != std::string::npos && b.said("because of exception C0000027"));
    // Round in a circle
    b.head() = inner;
    b.word(inner) = inner;
    CHECK_EQ(b.raise(kCode), '!');
}

TEST_CASE(unwinds) {
    Bed b;
    // To a frame that was left already
    b.frame('a', Search);
    b.frame('b', Take);
    const uint32_t gone = b.frame('c', Search);
    b.head() = b.word(gone);
    CHECK_EQ(b.ends([&] { b.call("RtlUnwind", {gone, 0, 0, 0}); }), 'b');
    CHECK(same(b.seen, {{'b', kInvalidUnwindTarget, 1}}));

    // Without a record it makes one; the frame at the end of the chain
    b.seen.clear();
    b.ctx->ebp.u32 = 0x4444;
    CHECK_EQ(b.call("RtlUnwind", {kNoFrame, 0x1111, 0, 0x55}), 0x55u);
    CHECK(same(b.seen, {{'b', kUnwind, 2}, {'a', kUnwind, 2}}));
    CHECK(b.head() == kNoFrame && b.ctx->ebp.u32 == 0x4444);

    // To nowhere: everything is taken away, and that is the end of the thread's code
    b.seen.clear();
    b.frame('d', Search);
    b.frame('e', Search);
    CHECK_EQ(b.ends([&] { b.call("RtlUnwind", {0, 0, 0, 0}); }), '!');
    CHECK(same(b.seen, {{'e', kUnwind, 6}, {'d', kUnwind, 6}}));

    // To a frame that is not on this chain, above all that are
    b.seen.clear();
    b.frame('f', Search);
    CHECK_EQ(b.ends([&] { b.call("RtlUnwind", {b.head() + 32, 0, 0, 0}); }), '!');
    CHECK(b.why.find("is not on the thread's chain") != std::string::npos);
}

TEST_CASE(nobody) {
    Bed b;
    b.frame('a', Search);
    const uint32_t inner = b.frame('b', Search);
    CHECK_EQ(b.ends([&] { b.call("RtlRaiseException", {b.record(kCxxThrow, 1, {0x19930520, 0x111, 0x222})}); }), '!');
    CHECK_EQ(b.address, kBack);
    CHECK(b.why.find("E06D7363 (C++ throw)") != std::string::npos && b.why.find("00012345") != std::string::npos);
    CHECK(b.said("parameters 19930520 00000111 00000222"));
    CHECK(b.said("frame " + hex(inner) + ", handler " + hex(b.handler)));
}

// A record that is not there.
TEST_CASE(null_record) {
    Bed b;
    b.frame('a', Take);
    b.look = [](ExceptionRecord& r, Context&) { CHECK(r.Code == kAccessViolation && r.Parameters == 2 && r.Information[0] == 1 && r.Information[1] == 0); };
    CHECK_EQ(b.ends([&] { b.call("RtlRaiseException", {0}); }), 'a');
    CHECK(b.seen.size() == 1);
    b.frame('b', Continue);                                                                  // and one who says "again" is not asked for ever
    CHECK_EQ(b.ends([&] { b.call("RtlRaiseException", {0}); }), '!');
}

// A handler that continues whatever it is asked: each answer raises another exception, until the stack is used up.
TEST_CASE(no_room) {
    Bed b;
    b.frame('a', Continue);
    CHECK_EQ(b.ends([&] { b.call("RtlRaiseStatus", {0xC0000017}); }), '!');
    CHECK(b.why.find("no room for a handler") != std::string::npos && b.why.find("it began with exception C0000017") != std::string::npos);
    CHECK(b.seen.size() > 20);
}

// In a DPC the frames of the interrupted thread are not asked.
static uint32_t t_dpc;
static void deferred(X86Context& ctx, uint32_t, uint32_t with_frame, uint32_t, uint32_t) {
    Bed& b = *t_bed;
    CHECK(b.bridge.processor().in_interrupt());
    b.ctx = &ctx;
    const uint32_t head = b.head(), esp = ctx.esp.u32;
    if (with_frame) b.frame('d', Take);
    CHECK_EQ(b.raise(kCode), 'd');                                                           // without a frame of its own: the run ends here
    b.head() = head;
    ctx.esp.u32 = esp;
}
static uint32_t title(X86Context& ctx, uint32_t) {
    Bed& b = *t_bed;
    b.ctx = &ctx;
    b.frame('t', Take);
    KDpc& d = *b.k.ptr<KDpc>(t_dpc);
    d.DeferredContext = 1;
    b.bridge.processor().queue_dpc(t_dpc, 0, 0);
    CHECK(same(b.seen, {{'d', kCode, 0}}));
    b.ctx = &ctx;
    CHECK_EQ(b.raise(kCode), 't');
    b.seen.clear();
    b.call("RtlRaiseException", {b.record(kCode)});
    return 0;
}
static void alone(X86Context& ctx, uint32_t, uint32_t, uint32_t, uint32_t) { t_bed->ctx = &ctx; t_bed->call("RtlRaiseException", {t_bed->record(kCode)}); }
static uint32_t title_alone(X86Context& ctx, uint32_t) {
    t_bed->ctx = &ctx;
    t_bed->frame('t', Take);
    t_bed->bridge.processor().queue_dpc(t_dpc, 0, 0);
    return 0;
}
TEST_CASE(in_a_dpc) {
    Bed b;
    t_dpc = b.k.allocate(sizeof(KDpc));
    b.k.ptr<KDpc>(t_dpc)->DeferredRoutine = b.bridge.exports().callback(&x86::host_function<&deferred>, "deferred");
    bool taken = false;
    try { b.bridge.run_from(b.bridge.exports().callback(&x86::host_function<&title>, "title")); } catch (const Taken& t) { taken = t.id == 't'; }
    CHECK(taken);
    b.seen.clear();
    b.k.ptr<KDpc>(t_dpc)->DeferredRoutine = b.bridge.exports().callback(&x86::host_function<&alone>, "alone");
    CHECK_EQ(b.ends([&] { b.bridge.run_from(b.bridge.exports().callback(&x86::host_function<&title_alone>, "title_alone")); }), '!');
    CHECK(b.seen.empty() && b.why.find("no handler takes it") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(taken);
    RUN(arguments);
    RUN(continued);
    RUN(raised_by_ex);
    RUN(noncontinuable);
    RUN(no_answer);
    RUN(nested);
    RUN(collided);
    RUN(bad_frames);
    RUN(unwinds);
    RUN(nobody);
    RUN(null_record);
    RUN(no_room);
    RUN(in_a_dpc);
TEST_MAIN_END
