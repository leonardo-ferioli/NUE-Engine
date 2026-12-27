// The same chains of frames through this console's walk and through the one of the Windows layer (nue::legacy_win32, Seh), which was written apart from it, as a state machine:
// the same handlers in the same order, with the same records. What Seh does not have (frames of the kernel's own) is not in these scripts.
//
// Seh is one file that needs nothing of its module, so it is compiled here and the kernel's tests do not lean on the other layer.
#include "test_seh.hpp"

#include "../src/legacy/win32/src/seh.cpp"

#include <algorithm>
#include <memory>

using namespace seh_test;
namespace win32 = nue::legacy::win32;

namespace {

struct Script {
    uint32_t code = 0, flags = 0;
    std::vector<uint32_t> parameters;
    std::vector<Action> frames;                                                 // the outermost one first
};
struct Event {                                                                  // one call of a handler
    uint32_t frame, code, flags, address, parameters, first, last;
    bool operator==(const Event&) const = default;
};
struct Outcome {
    std::vector<Event> events;
    char end = 0;                                                               // '.' it went on, 't' a frame took it, '!' nobody did
    uint32_t head = 0, value = 0;                                               // the first frame of the chain, by its number, and what the unwind returned
    bool operator==(const Outcome&) const = default;
};
constexpr uint32_t kNone = 0xFFFF;
constexpr uint32_t kReturned = 0x77;

struct Random {                                                                 // the same on every host
    uint32_t state = 12345;
    uint32_t operator()(uint32_t below) { state = state * 1664525 + 1013904223; return (state >> 8) % below; }
};
Script make(Random& random) {
    Script s;
    s.code = 0xE0000000 + random(1000);
    s.flags = random(4) == 0;                                                   // cannot be continued: then no frame tries to
    for (uint32_t n = random(16); n > 0; --n) s.parameters.push_back(random(1u << 20));
    for (uint32_t n = 1 + random(9); n > 0; --n) {
        const uint32_t r = random(10);
        s.frames.push_back(r == 0 ? Take : r == 1 && !s.flags ? Continue : Search);
    }
    return s;
}

// The number of a frame in the script.
uint32_t number(const std::vector<uint32_t>& frames, uint32_t frame) {
    const auto n = std::find(frames.begin(), frames.end(), frame);
    return n == frames.end() ? kNone : uint32_t(n - frames.begin());
}

// ---------------------------------------------------------------------------------------------------- this console
std::vector<uint32_t> t_frames;
std::vector<Event> t_events;
// The bed's handler does what a frame says; this one, in front of it, takes the notes.
uint32_t noting(X86Context& ctx, uint32_t record, uint32_t frame, uint32_t context, uint32_t dispatcher) {
    const ExceptionRecord& r = *t_bed->k.ptr<ExceptionRecord>(record);
    t_events.push_back({number(t_frames, frame), r.Code, r.Flags, r.Address, r.Parameters, r.Information[0], r.Parameters ? r.Information[r.Parameters - 1] : 0});
    return Bed::handle(ctx, record, frame, context, dispatcher);
}
Outcome console(const Script& s, Bed& b, uint32_t handler) {
    const uint32_t esp = b.ctx->esp.u32, record = b.record(s.code, s.flags);
    t_frames.clear();
    t_events.clear();
    for (const Action a : s.frames) {
        t_frames.push_back(b.frame('x', a));
        b.word(t_frames.back() + 4) = handler;
    }
    ExceptionRecord& r = *b.k.ptr<ExceptionRecord>(record);
    r.Parameters = uint32_t(s.parameters.size());
    std::copy(s.parameters.begin(), s.parameters.end(), r.Information);
    Outcome out;
    out.end = b.ends([&] { b.call("RtlRaiseException", {record}); });
    if (out.end == 'x') { out.end = 't'; out.value = b.value; }
    out.head = number(t_frames, b.head());
    out.events = t_events;
    b.head() = kNoFrame;
    b.ctx->esp.u32 = esp;
    b.k.free(record);
    return out;
}

// ---------------------------------------------------------------------------------------------------- Windows
struct Cpu final : win32::GuestCpuState {
    win32::GuestRegs r;
    uint32_t block = 0;
    win32::GuestRegs regs() const override { return r; }
    void set_regs(const win32::GuestRegs& v) override { r = v; }
    uint32_t teb() const override { return block; }
};
Outcome windows(const Script& s, nue::legacy::GuestMemory& memory) {
    constexpr uint32_t kHandler = 0x00401000, kAfterUnwind = 0x00402000;
    const win32::SehTokens tokens{0xF1000000, 0xF1000004, 0xF1000008};
    constexpr uint32_t kBytes = 0x10000;
    win32::Seh seh(memory, tokens);
    Cpu cpu;
    Outcome out;
    const uint32_t stack = memory.alloc(kBytes);
    cpu.block = memory.alloc(0x100);
    const auto get = [&](uint32_t a) { uint32_t v = 0; CHECK(memory.read_u32(a, &v)); return v; };
    const auto put = [&](uint32_t a, uint32_t v) { CHECK(memory.write_u32(a, v)); };
    put(cpu.block, 0xFFFFFFFF);
    uint32_t esp = stack + kBytes - 64;
    std::vector<uint32_t> at;
    for (size_t n = 0; n < s.frames.size(); ++n) {
        esp -= 16;
        put(esp, get(cpu.block));
        put(esp + 4, kHandler);
        put(cpu.block, esp);
        at.push_back(esp);
    }
    const uint32_t arguments = memory.alloc(64);
    for (uint32_t n = 0; n < s.parameters.size(); ++n) put(arguments + 4 * n, s.parameters[n]);
    esp -= 20;                                                                  // four arguments and a return address: the call of RaiseException
    put(esp, kBack);
    cpu.r.esp = esp;
    try {
        CHECK(!seh.raise_exception(cpu, kBack, s.code, s.flags, uint32_t(s.parameters.size()), arguments).completed);
        for (;;) {
            if (cpu.r.eip == kBack) { out.end = '.'; break; }
            if (cpu.r.eip == kAfterUnwind) { out.end = 't'; out.value = cpu.r.eax; break; }
            if (cpu.r.eip != kHandler) { seh.handler_returned(cpu); continue; }
            const uint32_t sp = cpu.r.esp, record = get(sp + 4), frame = get(sp + 8), flags = get(record + 4), parameters = get(record + 0x10), n = number(at, frame);
            out.events.push_back({n, get(record), flags, get(record + 0x0C), parameters, get(record + 0x14), parameters ? get(record + 0x14 + 4 * (parameters - 1)) : 0});
            CHECK(n < at.size());
            if (n >= at.size()) break;
            if (!(flags & 6) && s.frames[n] == Take) {                          // it asks for the unwind from inside the handler
                cpu.r.esp = sp - 20;
                put(cpu.r.esp, kAfterUnwind);
                CHECK(!seh.rtl_unwind(cpu, kAfterUnwind, frame, kAfterUnwind, record, kReturned).completed);
                continue;
            }
            cpu.r.eax = !(flags & 6) && s.frames[n] == Continue ? 0 : 1;
            cpu.r.eip = get(sp);
            cpu.r.esp = sp + 20;
        }
    } catch (const win32::GuestFault&) {
        out.end = '!';
    }
    out.head = number(at, get(cpu.block));
    for (const uint32_t a : {stack, cpu.block, arguments}) memory.free(a);
    return out;
}
}  // namespace

TEST_CASE(same_walks) {
    const std::unique_ptr<nue::legacy::ArenaMemory> memory = nue::legacy::ArenaMemory::create();
    CHECK(memory != nullptr);
    if (!memory) return;
    Bed bed;
    const uint32_t handler = bed.bridge.exports().callback(&x86::host_function<&noting, x86::Convention::Cdecl>, "the handler that takes notes");
    Random random;
    unsigned ends[3] = {};
    for (int n = 0; n < 400; ++n) {
        const Script s = make(random);
        const Outcome here = console(s, bed, handler), there = windows(s, *memory);
        ++ends[here.end == '.' ? 0 : here.end == 't' ? 1 : 2];
        CHECK(here == there);
        if (here == there) continue;
        std::printf("  script %d: %zu frames, here '%c' with %zu calls and head %u, there '%c' with %zu calls and head %u\n", n, s.frames.size(), here.end, here.events.size(), unsigned(here.head),
                    there.end, there.events.size(), unsigned(there.head));
        for (const std::vector<Event>* list : {&here.events, &there.events})
            for (const Event& e : *list)
                std::printf("    %s frame %u code %08X flags %X from %08X, %u parameters, %X to %X\n", list == &here.events ? "here " : "there", unsigned(e.frame), unsigned(e.code), unsigned(e.flags),
                            unsigned(e.address), unsigned(e.parameters), unsigned(e.first), unsigned(e.last));
    }
    std::printf("  %u went on, %u were taken, %u by nobody\n", ends[0], ends[1], ends[2]);
    CHECK(ends[0] > 20 && ends[1] > 20 && ends[2] > 20);
}

TEST_MAIN_BEGIN
    RUN(same_walks);
TEST_MAIN_END
