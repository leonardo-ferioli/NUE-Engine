// Faults of the processor: the bridge names the instruction, which lies in guest memory here as it does in a title, and a handler decides how it goes on.
#include "test_seh.hpp"

#include "nue_legacy/x86/resume.hpp"

#include <iterator>

using namespace seh_test;

struct Page {
    static constexpr uint32_t kCode = 0x00020000, kData = 0x00020800;
    Bed b;
    X86Context& c = *b.ctx;
    Page() { CHECK(b.bridge.memory().map(kCode, 0x1000)); }
    void code(std::initializer_list<int> bytes) { uint8_t* p = b.k.ptr<uint8_t>(kCode); for (const int v : bytes) *p++ = uint8_t(v); }
    // The recompiled instruction found the fault, and the machine hears of it.
    char fault(uint32_t status) { return b.ends([&] { b.bridge.raise(c, kCode, status); }); }
};

TEST_CASE(what_a_handler_sees) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Take);
    p.code({0xF7, 0xF1});                                                                    // div ecx
    p.c.eax.u32 = 100;
    p.c.ecx.u32 = 0;
    const uint32_t esp = p.c.esp.u32;
    b.look = [&](ExceptionRecord& r, Context& c) {
        CHECK(r.Code == kDivideByZero && r.Flags == 0 && r.Address == Page::kCode && r.Parameters == 0 && r.Record == 0);
        CHECK(c.Eip == Page::kCode && c.Esp == esp && c.Eax == 100 && c.ContextFlags == 0x1002B);
    };
    CHECK_EQ(p.fault(kDivideByZero), 'a');
    CHECK_EQ(b.seen.size(), size_t(1));

    // int3 has more to say
    p.code({0xCC});
    p.c.ecx.u32 = 11;
    p.c.edx.u32 = 12;
    b.look = [&](ExceptionRecord& r, Context& c) {
        CHECK(r.Code == kBreakpoint && r.Address == Page::kCode && r.Parameters == 3 && r.Information[0] == 0 && r.Information[1] == 11 && r.Information[2] == 12);
        CHECK_EQ(c.Eip, Page::kCode);
    };
    CHECK_EQ(p.fault(kBreakpoint), 'a');
}

// "The divisor is 7 now, try again": the divide is done with what the context says, and the translated code goes on behind it.
TEST_CASE(repaired) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Repair);
    const uint32_t esp = p.c.esp.u32;
    p.code({0xF7, 0xF1});
    p.c.eax.u32 = 100;
    p.c.edx.u32 = p.c.ecx.u32 = 0;
    b.repair = [](Context& c) { c.Ecx = 7; };
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK(p.c.eax.u32 == 14 && p.c.edx.u32 == 2 && p.c.ecx.u32 == 7 && p.c.esp.u32 == esp && b.seen.size() == 1);

    // idiv dword [esi + ebx * 4 + 8], repaired by way of ebx
    p.code({0xF7, 0x7C, 0x9E, 0x08});
    b.word(Page::kData + 8 + 4 * 3) = uint32_t(-7);
    p.c.eax.u32 = 100;
    p.c.edx.u32 = 0;
    p.c.esi.u32 = Page::kData;
    p.c.ebx.u32 = 0;
    b.repair = [](Context& c) { c.Ebx = 3; };
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK(p.c.eax.u32 == uint32_t(-14) && p.c.edx.u32 == 2);

    // div word [ebp - 2] and div ch: the other widths
    p.code({0x66, 0xF7, 0x75, 0xFE});
    p.c.ebp.u32 = Page::kData + 0x102;
    b.word(Page::kData + 0x100) = 0xFFFF0000u;
    p.c.eax.u32 = 0xAAAA0064;
    p.c.edx.u32 = 0xBBBB0000;
    b.repair = [&](Context&) { b.word(Page::kData + 0x100) = 0xFFFF0007u; };
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK(p.c.eax.u32 == 0xAAAA000E && p.c.edx.u32 == 0xBBBB0002);
    p.code({0xF6, 0xF5});
    p.c.eax.u32 = 0x55550064;
    p.c.ecx.u32 = 0;
    b.repair = [](Context& c) { c.Ecx = 0x0700; };
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK_EQ(p.c.eax.u32, 0x5555020Eu);

    // div dword [address], and through the thread block: fs:[eax + 10h]
    p.code({0xF7, 0x35, 0x40, 0x08, 0x02, 0x00});
    p.c.eax.u32 = 9;
    p.c.edx.u32 = 0;
    b.repair = [&](Context&) { b.word(Page::kData + 0x40) = 2; };
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK(p.c.eax.u32 == 4 && p.c.edx.u32 == 1);
    p.code({0x64, 0xF7, 0x70, 0x10});
    p.c.eax.u32 = 4;
    p.c.edx.u32 = 0;
    b.repair = [&](Context&) { b.word(p.c.fs_base + 0x14) = 3; };
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK(p.c.eax.u32 == 1 && p.c.edx.u32 == 1);
}

// The second attempt faults in another way, the third one passes.
TEST_CASE(repaired_twice) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Repair);
    p.code({0xF7, 0xF1});
    p.c.eax.u32 = 10;
    p.c.edx.u32 = 5;
    p.c.ecx.u32 = 0;
    b.repair = [&](Context& c) { if (b.seen.size() == 1) c.Ecx = 2; else c.Edx = 1; };
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK(same(b.seen, {{'a', kDivideByZero, 0}, {'a', kIntegerOverflow, 0}}));
    CHECK_EQ(p.c.eax.u32, 0x80000005u);
    // The operand is sent to where nothing is: an access violation, with the address
    b.seen.clear();
    p.code({0xF7, 0x31});                                                                    // div dword [ecx]
    p.c.ecx.u32 = Page::kData + 0x80;
    p.c.edx.u32 = 0;
    b.look = [&](ExceptionRecord& r, Context&) { if (b.seen.size() == 2) CHECK(r.Parameters == 2 && r.Information[0] == 0 && r.Information[1] == 0x00000040); };
    b.word(Page::kData + 0x84) = 5;
    b.repair = [&](Context& c) { c.Ecx = b.seen.size() == 1 ? 0x40 : Page::kData + 0x84; };
    p.c.eax.u32 = 11;
    CHECK_EQ(p.fault(kDivideByZero), '.');
    CHECK(same(b.seen, {{'a', kDivideByZero, 0}, {'a', kAccessViolation, 0}}));
    CHECK(p.c.eax.u32 == 2 && p.c.edx.u32 == 1);
}

// "Go on behind it": the handler knows how long the instruction is.
TEST_CASE(passed_over) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Repair);
    static constexpr struct { int bytes[7]; uint32_t length, status, code; } kCases[] = {
        {{0xF7, 0xF1}, 2, kDivideByZero, kDivideByZero},
        {{0xF7, 0xBC, 0x24, 0x10, 0x00, 0x00, 0x00}, 7, kDivideByZero, kDivideByZero},        // idiv dword [esp + 10h]
        {{0xF7, 0x34, 0x25, 0x00, 0x08, 0x02, 0x00}, 7, kDivideByZero, kDivideByZero},        // the same through a second byte without a register
        {{0x66, 0xF7, 0x30}, 3, kDivideByZero, kDivideByZero},
        {{0xD4, 0x00}, 2, kDivideByZero, kDivideByZero},                                     // aam
        {{0xCC}, 1, kBreakpoint, kBreakpoint},
        {{0xCD, 0x03}, 2, kBreakpoint, kBreakpoint},
        {{0xCD, 0x21}, 2, kPrivilegedInstruction, kPrivilegedInstruction},
        {{0x62, 0x01}, 2, kPrivilegedInstruction, kArrayBounds},                             // bound eax, [ecx]
    };
    for (const auto& c : kCases) {
        std::copy(std::begin(c.bytes), std::end(c.bytes), b.k.ptr<uint8_t>(Page::kCode));
        b.seen.clear();
        p.c.eax.u32 = p.c.ecx.u32 = Page::kData + 0x200;
        const uint32_t esp = p.c.esp.u32;
        b.repair = [&](Context& x) { x.Eip += c.length; x.Ebx = 0x600D; };
        p.c.ebx.u32 = 0;
        CHECK_EQ(p.fault(c.status), '.');
        CHECK(same(b.seen, {{'a', c.code, 0}}));
        CHECK(p.c.ebx.u32 == 0x600D && p.c.esp.u32 == esp);
    }
    // into and int1 tell when they are done: eip stands behind them, and "continue" alone is enough
    for (const int byte : {0xCE, 0xF1}) {
        p.code({byte});
        b.repair = [&](Context& x) { CHECK_EQ(x.Eip, Page::kCode + 1); };
        b.seen.clear();
        CHECK_EQ(p.fault(kPrivilegedInstruction), '.');
        CHECK(same(b.seen, {{'a', uint32_t(byte == 0xCE ? kIntegerOverflow : kSingleStep), 0}}));
    }
}

TEST_CASE(bounds) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Repair);
    p.code({0x62, 0x01});                                                                    // bound eax, [ecx]
    p.c.ecx.u32 = Page::kData;
    b.word(Page::kData) = uint32_t(-2);
    b.word(Page::kData + 4) = 5;
    p.c.eax.u32 = 6;
    b.repair = [&](Context& c) { c.Eax = b.seen.size() == 1 ? uint32_t(-3) : b.seen.size() == 2 ? 6 : uint32_t(-2); };
    CHECK_EQ(p.fault(kPrivilegedInstruction), '.');
    CHECK(b.seen.size() == 3 && p.c.eax.u32 == uint32_t(-2));
}

// fwait with an exception that is not masked: gone when the handler clears it in the context.
TEST_CASE(floating_point) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Repair);
    p.code({0x9B});
    x86::x87_fldcw(p.c, 0x0240);                                                             // nothing is masked
    x86::x87_push(p.c, 1.0);
    x86::x87_flag(p.c, 0x0004 | 0x0010);                                                     // a division by zero and an underflow
    b.look = [&](ExceptionRecord& r, Context& c) {
        CHECK(r.Address == Page::kCode && r.Parameters == 1 && r.Information[0] == 0);
        CHECK((c.FloatSave.StatusWord & 0x3F) == (b.seen.size() == 1 ? 0x14 : 0x10));
    };
    b.repair = [&](Context& c) { c.FloatSave.StatusWord &= b.seen.size() == 1 ? ~0x0004 : ~0x0010; };
    CHECK_EQ(b.ends([&] { x86::x87_unmasked(p.c, Page::kCode); }), '.');
    CHECK(same(b.seen, {{'a', 0xC000008E, 0}, {'a', 0xC0000093, 0}}));
    CHECK((p.c.fsw & 0x80FF) == 0 && x86::x87_get(p.c, 0) == 1.0);

    // Or when it masks it
    b.seen.clear();
    b.look = [](ExceptionRecord&, Context&) {};
    b.repair = [](Context& c) { c.FloatSave.ControlWord |= 0x0010; };
    x86::x87_flag(p.c, 0x0010);
    CHECK_EQ(b.ends([&] { x86::x87_unmasked(p.c, Page::kCode); }), '.');
    CHECK(same(b.seen, {{'a', 0xC0000093, 0}}));
    CHECK((p.c.fsw & 0x80FF) == 0x0010 && p.c.fcw == 0x0250);
}

TEST_CASE(in_vain) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Continue);
    const auto again = [&](std::initializer_list<int> bytes) {
        p.code(bytes);
        p.c.ecx.u32 = 0;
        CHECK_EQ(p.fault(kDivideByZero), '!');
        CHECK(b.address == Page::kCode && b.why.find("nothing changes") != std::string::npos);
    };
    again({0xF7, 0xF1});
    again({0xD4, 0x00});
    p.code({0xCC});
    CHECK_EQ(p.fault(kBreakpoint), '!');
}

// Somewhere else: only to places the recompiler knows how to enter.
static void nothing(X86Context& __restrict, uint8_t*) { CHECK(false); }
TEST_CASE(elsewhere) {
    Page p;
    Bed& b = p.b;
    b.frame('a', Repair);
    p.code({0xF7, 0xF1});
    b.repair = [](Context& c) { c.Eip = 0x00031234; };
    CHECK_EQ(p.fault(kDivideByZero), '!');
    CHECK(b.address == 0x00031234 && b.why.find("in the middle of a function") != std::string::npos && b.why.find("C0000094") != std::string::npos);
    CHECK_EQ(b.raise(0xE0000001), '!');
    CHECK_EQ(b.address, 0x00031234u);

    // An __except block: resumed with the registers of the context
    b.bridge.functions().set(0x00031234, &nothing, x86::kFunctionResume);
    b.repair = [](Context& c) { c.Eip = 0x00031234; c.Esp = 0xD0004440; c.Ebp = 0xD0004480; c.Esi = 77; };
    for (int n = 0; n < 2; ++n) {
        const uint32_t esp = p.c.esp.u32;
        bool resumed = false;
        try {
            if (n) p.fault(kDivideByZero); else b.raise(0xE0000001);
        } catch (const x86::X86Resume& r) {
            resumed = r.target == 0x00031234 && r.frame == 0xD0004480 && r.r[x86::X86_ESP].u32 == 0xD0004440 && r.r[x86::X86_ESI].u32 == 77 && !r.owner;
        }
        CHECK(resumed);
        p.c.esp.u32 = esp;
    }
}

// What the functions of the kernel raise themselves.
TEST_CASE(of_the_kernel) {
    Bed b;
    b.frame('a', Take);
    const uint32_t second = b.frame('b', Continue);
    X86Context& c = *b.ctx;
    const auto kernel = [&](NtStatus status) {                                               // a function of the kernel that was called from kBack raises
        x86::x86_push32(c, c.base, kBack);
        const uint32_t esp = c.esp.u32;
        b.k.raise(c, status);
        CHECK_EQ(c.esp.u32, esp);
        c.esp.u32 += 4;
    };
    b.look = [&](ExceptionRecord& r, Context& x) {
        CHECK(r.Address == kBack && x.Eip == kBack);
        if (r.Code != uint32_t(kStatusMutantNotOwned)) b.act(second, Search);
    };
    CHECK_EQ(b.ends([&] { kernel(kStatusMutantNotOwned); }), 'a');
    CHECK(same(b.seen, {{'b', uint32_t(kStatusMutantNotOwned), 1}, {'b', kNoncontinuableException, 1}, {'a', kNoncontinuableException, 1}, {'b', kNoncontinuableException, 3}}));
    // A null pointer: the function goes on when the handler says so
    b.seen.clear();
    b.frame('c', Continue);
    b.look = [&](ExceptionRecord& r, Context&) { CHECK(r.Address == kBack && r.Parameters == 2 && r.Information[0] == 0 && r.Information[1] == 0); };
    CHECK_EQ(b.ends([&] { kernel(NtStatus(0xC0000005)); }), '.');
    CHECK(same(b.seen, {{'c', kAccessViolation, 0}}));
}

TEST_MAIN_BEGIN
    RUN(what_a_handler_sees);
    RUN(repaired);
    RUN(repaired_twice);
    RUN(passed_over);
    RUN(bounds);
    RUN(floating_point);
    RUN(in_vain);
    RUN(elsewhere);
    RUN(of_the_kernel);
TEST_MAIN_END
