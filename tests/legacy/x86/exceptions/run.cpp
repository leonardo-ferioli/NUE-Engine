#include "run.hpp"

namespace exceptions_test {
namespace {
uint32_t load(const X86Context& ctx, uint32_t address) { return x86_ram_load<uint32_t>(ctx.base, address); }
void store(X86Context& ctx, uint32_t address, uint32_t v) { x86_ram_store<uint32_t>(ctx.base, address, v); }

constexpr uint32_t kRecord = 0x50, kContext = 0x2CC, kSpace = 0x400;            // bytes: EXCEPTION_RECORD, CONTEXT, and both with room for what a handler looks at below

// Record and context below the stack of whoever raises. Returns the address of the record; the context stands behind it.
uint32_t make_record(X86Context& ctx, uint32_t code, uint32_t flags, uint32_t address) {
    const uint32_t esp = ctx.esp.u32, record = (esp - kSpace) & ~15u, context = record + kRecord;
    ctx.esp.u32 = record - 16;
    std::memset(ctx.base + record, 0, kRecord + kContext);
    store(ctx, record, code);
    store(ctx, record + 4, flags);
    store(ctx, record + 0x0C, address);
    store(ctx, context + 0x9C, ctx.edi.u32);
    store(ctx, context + 0xA0, ctx.esi.u32);
    store(ctx, context + 0xA4, ctx.ebx.u32);
    store(ctx, context + 0xA8, ctx.edx.u32);
    store(ctx, context + 0xAC, ctx.ecx.u32);
    store(ctx, context + 0xB0, ctx.eax.u32);
    store(ctx, context + 0xB4, ctx.ebp.u32);
    store(ctx, context + 0xB8, address);
    store(ctx, context + 0xC4, esp);
    return record;
}
}  // namespace

void Kernel::dispatch(X86Context& ctx, uint32_t code, uint32_t flags, uint32_t address, uint32_t count, uint32_t parameters) {
    ++raised;
    measure();
    X86Reg before[8];
    std::copy(std::begin(ctx.r), std::end(ctx.r), std::begin(before));
    const uint32_t record = make_record(ctx, code, flags, address);
    store(ctx, record + 0x10, count);
    for (uint32_t n = 0; n < count && n < 15; ++n) store(ctx, record + 0x14 + 4 * n, load(ctx, parameters + 4 * n));
    for (uint32_t frame = load(ctx, ctx.fs_base); frame != kNone; frame = load(ctx, frame)) {
        CHECK(frame % 4 == 0 && frame > record && frame < GuestHost::kStack + GuestHost::kStackBytes);
        const uint32_t answer = call_guest(ctx, load(ctx, frame + 4), {record, frame, record + kRecord, 0});
        if (answer == 0) {                                                      // go on where it was raised
            std::copy(std::begin(before), std::end(before), std::begin(ctx.r));
            return;
        }
        CHECK_EQ(answer, 1u);
    }
    throw Unhandled{code, address};
}

uint32_t Kernel::unwind(X86Context& ctx, uint32_t target, uint32_t, uint32_t record, uint32_t value) {
    const uint32_t esp = ctx.esp.u32, own = make_record(ctx, 0xC0000027, 0, load(ctx, esp));
    if (!record) record = own;
    store(ctx, record + 4, load(ctx, record + 4) | 2 | (target ? 0 : 4));
    for (uint32_t frame; (frame = load(ctx, ctx.fs_base)) != target;) {
        CHECK(frame != kNone);
        if (frame == kNone) break;
        CHECK_EQ(call_guest(ctx, load(ctx, frame + 4), {record, frame, own + kRecord, 0}), 1u);
        store(ctx, ctx.fs_base, load(ctx, frame));
    }
    ctx.esp.u32 = esp;
    ctx.ebx.u32 = ctx.esi.u32 = ctx.edi.u32 = 0xDEADDEAD;
    return value;
}

uint32_t Kernel::host(X86Context& ctx, uint32_t routine) {
    struct Holds {
        Kernel& k;
        explicit Holds(Kernel& kernel) : k(kernel) { ++k.held; ++k.taken; }
        ~Holds() { --k.held; }
    } holds(*static_cast<Kernel*>(ctx.machine));
    return call_guest(ctx, routine, {});
}

bool Bed::begin(const std::string& folder) {
    if (!open(folder, guest_module, &kernel)) return false;
    functions.set(0xB0000010, &host_function<&Kernel::raise_exception>, kFunctionPlain, "raise");
    functions.set(0xB0000020, &host_function<&Kernel::unwind>, kFunctionPlain, "unwind");
    functions.set(0xB0000030, &host_function<&Kernel::host>, kFunctionPlain, "host");
    functions.set(0xB0000040, &host_function<&Kernel::mark>, kFunctionPlain, "mark");
    put(at("import.raise"), 0xB0000010);
    put(at("import.unwind"), 0xB0000020);
    put(at("import.host"), 0xB0000030);
    put(at("import.mark"), 0xB0000040);
    return true;
}

uint32_t Bed::run(const std::string& name, std::initializer_list<uint32_t> arguments) {
    const uint32_t words = uint32_t(arguments.size()), esp = ctx.esp.u32;
    ctx.ebx.u32 = 0xB0B0B0B0;
    ctx.esi.u32 = 0x51515151;
    ctx.edi.u32 = 0xD1D1D1D1;
    ctx.ebp.u32 = 0xEB9EB9EB;
    for (const uint32_t* a = arguments.end(); a != arguments.begin();) x86_push32(ctx, ctx.base, *--a);
    x86_push32(ctx, ctx.base, kReturnToHost);
    x86_call(ctx, ctx.base, labels.at(name));
    CHECK_EQ(ctx.esp.u32, esp - 4 * words);
    ctx.esp.u32 = esp;
    CHECK(ctx.ebx.u32 == 0xB0B0B0B0 && ctx.esi.u32 == 0x51515151 && ctx.edi.u32 == 0xD1D1D1D1 && ctx.ebp.u32 == 0xEB9EB9EB);
    CHECK_EQ(get(kBlock), kNone);
    return ctx.eax.u32;
}

std::vector<uint32_t> Bed::log() {
    std::vector<uint32_t> v;
    for (uint32_t n = 0; n < get(at("log.count")); ++n) v.push_back(get(at("log") + 4 * n));
    put(at("log.count"), 0);
    return v;
}
void Bed::recover() {
    ctx.esp.u32 = kStack + kStackBytes - 64;
    put(kBlock, kNone);
}
}  // namespace exceptions_test

int main(int argc, char** argv) {
    using namespace exceptions_test;
    if (argc != 3) return 2;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    static constexpr struct { const char* name; void (*run)(Bed&); } kCases[] = {
        {"seh_except", run_except}, {"seh_finally", run_finally}, {"seh_retry", run_retry}, {"seh_recursive", run_recursive}, {"seh_inside", run_inside}, {"divide", run_divide},
        {"abandon", run_abandon}, {"cxx_catch", run_catch}, {"cxx_nested", run_nested}, {"cxx_rounds", run_rounds}, {"longjmp", run_longjmp}, {"longjmp_loops", run_longjmp_loops}};
    Bed g;
    if (!g.begin(argv[1])) return 1;
    int ran = 0;
    try {
        for (const auto& c : kCases) if (std::string(argv[2]) == c.name) { c.run(g); ++ran; }
    } catch (const std::exception& e) {
        std::printf("  the guest stopped: %s\n", e.what());
        return 1;
    } catch (const Unhandled& e) {
        std::printf("  nobody took exception %08X of %08X\n", unsigned(e.code), unsigned(e.address));
        return 1;
    } catch (const X86Resume& e) {
        std::printf("  nobody owns the place %08X, thrown to with ebp %08X and esp %08X\n", unsigned(e.target), unsigned(e.frame), unsigned(e.r[X86_ESP].u32));
        return 1;
    }
    x86_forget_setjmps(g.ctx);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() || ran != 1 ? 1 : 0;
}
