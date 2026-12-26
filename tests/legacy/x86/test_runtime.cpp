// The run time without the recompiler: the function table, conventions, resuming, fibers, the program folder.
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/x86/fiber.hpp"
#include "nue_legacy/x86/host_call.hpp"
#include "nue_legacy/x86/machine.hpp"
#include "nue_legacy/x86/program.hpp"
#include "nue_legacy/x86/resume.hpp"
#include "nue_test.h"

#include <algorithm>
#include <filesystem>
#include <memory>

using namespace nue::legacy::x86;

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
};

static void nothing(X86Context& __restrict ctx, uint8_t*) { ctx.esp.u32 += 4; }

TEST_CASE(table) {
    FunctionTable t;
    for (uint32_t n = 1; n <= 5000; ++n) t.set(0x11000 + 7 * n, &nothing);
    CHECK_EQ(t.size(), size_t(5000));
    bool all = true;
    for (uint32_t n = 1; n <= 5000; ++n) all &= t.find(0x11000 + 7 * n) != nullptr && t.find(0x11000 + 7 * n + 1) == nullptr;
    CHECK(all);
    t.clear(0x11007);
    CHECK(t.find(0x11007) == nullptr);
    CHECK(t.find(0x1100E) != nullptr);
    CHECK_EQ(t.size(), size_t(4999));
}

static uint64_t mix(X86Context& ctx, uint32_t a, uint16_t b, uint64_t c, int8_t d) { return ctx.ebx.u32 + a + b + c + uint64_t(int64_t(d)); }
static double half(float v) { return v / 2; }
static uint32_t varargs(uint32_t n, VarArgs more) { uint32_t s = 0; while (n--) s = s * 10 + more.next<uint32_t>(); return s + uint32_t(more.next<double>()); }

TEST_CASE(conventions) {
    Bed b;
    static_assert(argument_bytes<&mix> == 20);
    b.functions.set(0x1000, &host_function<&mix, Convention::Stdcall>);
    b.functions.set(0x1010, &host_function<&mix, Convention::Fastcall>);
    b.functions.set(0x1020, &host_function<&half>);
    b.functions.set(0x1030, &host_function<&varargs, Convention::Cdecl>);
    b.ctx.ebx.u32 = 1000;
    CHECK_EQ(call_guest(b.ctx, 0x1000, {1, 0xFFFF0002, 3, 4, 0xFF}), 1005u);     // 1000 + 1 + 2 + (4 << 32 | 3) - 1
    CHECK_EQ(b.ctx.edx.u32, 4u);
    b.ctx.ecx.u32 = 1; b.ctx.edx.u32 = 2;
    CHECK_EQ(call_guest(b.ctx, 0x1010, {3, 4, 0xFF}), 1005u);
    uint32_t bits;
    const float f = 5.0f;
    std::memcpy(&bits, &f, 4);
    call_guest(b.ctx, 0x1020, {bits});
    CHECK_EQ(x87_get(b.ctx, 0), 2.5);
    const double d = 7.0;
    uint32_t w[2];
    std::memcpy(w, &d, 8);
    CHECK_EQ(call_guest(b.ctx, 0x1030, {3, 1, 2, 3, w[0], w[1]}), 130u);
    CHECK_EQ(b.ctx.esp.u32, 0x80FF00u);
    // the callee removes its arguments: what a stdcall function does to esp, seen from inside the guest
    x86_push32(b.ctx, b.ctx.base, 0); x86_push32(b.ctx, b.ctx.base, 0); x86_push32(b.ctx, b.ctx.base, 0); x86_push32(b.ctx, b.ctx.base, 0); x86_push32(b.ctx, b.ctx.base, 0);
    x86_push32(b.ctx, b.ctx.base, 0x1234);
    x86_call(b.ctx, b.ctx.base, 0x1000);
    CHECK_EQ(b.ctx.esp.u32, 0x80FF00u);
}

// A function with a place to resume at, written as the recompiler writes it: the place counts down and throws to the same activation until it is done.
static int t_depth = 0, t_most = 0;
static void place(X86Context& __restrict ctx, uint8_t* base) {
    struct Depth { Depth() { t_most = std::max(t_most, ++t_depth); } ~Depth() { --t_depth; } } depth;
    ctx.esp.u32 = ctx.ebp.u32 - 64;                                             // as an __except block begins
    if (--ctx.ebx.u32) { x86_push32(ctx, base, 0); x86_call(ctx, base, 0x2010); }
    ctx.esp.u32 = ctx.ebp.u32;
    ctx.ebp.u32 = x86_pop32(ctx, base);
    ctx.esp.u32 += 4;
}
static void owner(X86Context& __restrict ctx, uint8_t* base) {
    const X86Activation self{ctx.esp.u32};
    X86Resume resume;
    try {
        x86_push32(ctx, base, ctx.ebp.u32);
        ctx.ebp.u32 = ctx.esp.u32;
        ctx.esp.u32 -= 64;
        x86_push32(ctx, base, 0);
        x86_call(ctx, base, 0x2010);
        return;
    } catch (const X86Resume& e) {
        if (e.target != 0x2010 || !self.owns(e)) throw;
        resume = e;
    }
    x86_resume(ctx, base, resume, self);
}
TEST_CASE(resuming) {
    Bed b;
    b.functions.set(0x2000, &owner);
    b.functions.set(0x2010, &place, kFunctionResume);
    b.ctx.ebx.u32 = 20000;
    b.ctx.ebp.u32 = 0xABCD;
    call_guest(b.ctx, 0x2000, {});
    CHECK_EQ(b.ctx.ebx.u32, 0u);
    CHECK_EQ(b.ctx.ebp.u32, 0xABCDu);
    CHECK_EQ(b.ctx.esp.u32, 0x80FF00u);
    CHECK_EQ(t_most, 1);                                                        // the host's stack does not grow with the rounds
}

struct Turns { HostFiber *main, *other; int steps = 0; bool caught = false; };
static void other(void* p) {
    Turns& t = *static_cast<Turns*>(p);
    for (;;) {
        ++t.steps;
        try { throw t.steps; } catch (int n) { t.caught = n == t.steps; }
        fiber_switch(t.other, t.main);
    }
}
TEST_CASE(fibers) {
    Turns t;
    t.main = fiber_from_thread();
    CHECK(t.main != nullptr);
    t.other = fiber_create(256 * 1024, &other, &t);
    CHECK(t.other != nullptr);
    for (int n = 1; n <= 3; ++n) { fiber_switch(t.main, t.other); CHECK(t.steps == n && t.caught); }
    fiber_destroy(t.other);
    fiber_end_thread(t.main);
}

TEST_CASE(program) {
    Program p;
    p.name = "guest";
    p.entry = 0x11000;
    p.sections.push_back({".text", 0x11000, 0x20, true, false, {1, 2, 3}});
    p.sections.push_back({"two words", 0x12000, 0x1000, false, true, {}});
    p.imports.push_back({0x12000, "xboxkrnl:8 DbgPrint", false, true});
    p.imports.push_back({0x12004, "xboxkrnl:49 HalReturnToFirmware", false, false});
    p.functions.push_back(0x11004);
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "nue_test_x86_program";
    std::string error;
    CHECK(save(p, folder, &error));
    Program q;
    CHECK(load(folder, q, &error));
    CHECK(q.name == p.name && q.entry == p.entry && q.functions == p.functions && q.sections.size() == 2 && q.imports.size() == 2);
    CHECK(q.sections[0].bytes == p.sections[0].bytes && q.sections[1].name == "two words" && q.sections[1].write && q.sections[0].execute);
    CHECK(q.imports[1].name == p.imports[1].name && !q.imports[1].returns && q.imports[0].returns);
    CHECK(code_hash(p) == code_hash(q));
    CHECK(q.bytes(0x11000, 3).size() == 3 && q.bytes(0x11001, 3).empty() && q.executable(0x11010) && !q.executable(0x12000));
    CHECK(!load(folder / "nothing", q, &error) && !error.empty());
    std::filesystem::remove_all(folder);
}

TEST_MAIN_BEGIN
    RUN(table);
    RUN(conventions);
    RUN(resuming);
    RUN(fibers);
    RUN(program);
TEST_MAIN_END
