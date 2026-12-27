// For the tests of exceptions: a chain of frames on a guest stack whose handlers are one host function. What each frame's handler does is written in the frame.
#pragma once
#include "kernel.hpp"
#include "seh/seh.hpp"
#include "nue_test.h"

#include <algorithm>
#include <functional>

namespace seh_test {
using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::system;
using namespace nue::legacy::xbox::system::seh;
namespace x86 = nue::legacy::x86;

inline constexpr uint32_t kBack = 0x00012345;               // where the title calls the kernel from
inline constexpr uint32_t kUnwindBack = 0x00012399;         // the same for a handler that unwinds

enum Action : uint32_t { Search, Continue, Take, Nonsense, RaiseAnother, RaiseInUnwind, Repair };
struct TestFrame { uint32_t Next, Handler, id, action; };
struct Seen {                                               // one call of a handler
    char id;
    uint32_t code, flags;
    bool operator==(const Seen&) const = default;
};
struct Taken { char id; uint32_t value; };                  // thrown where a real handler would jump into its block

struct Bed;
inline Bed* t_bed = nullptr;

struct Bed {
    StepClock clock;
    std::vector<std::string> log;
    Bridge bridge{{.clock = &clock, .log = [this](const std::string& s) { log.push_back(s); std::printf("  log: %s\n", s.c_str()); }}};
    System system{bridge};
    Kernel& k = system.kernel();
    X86Context* ctx = &bridge.processor().current().ctx;    // of the thread that stands for "none": it has a stack and a thread block as every other
    uint32_t handler = bridge.exports().callback(&x86::host_function<&Bed::handle, x86::Convention::Cdecl>, "the test's handler");
    std::vector<Seen> seen;
    std::function<void(ExceptionRecord&, Context&)> look = [](ExceptionRecord&, Context&) {};       // at every call that asks
    std::function<void(Context&)> repair = [](Context&) {};                                         // by Repair, which then says "continue"

    Bed() { t_bed = this; }
    ~Bed() { t_bed = nullptr; }
    Bed(const Bed&) = delete;

    uint32_t& word(uint32_t address) { return *k.ptr<uint32_t>(address); }
    uint32_t& head() { return k.ptr<Kpcr>(ctx->fs_base)->ExceptionList; }
    // A function of the title is entered and puts its frame on the chain.
    uint32_t frame(char id, Action action) {
        ctx->esp.u32 -= sizeof(TestFrame);
        *k.ptr<TestFrame>(ctx->esp.u32) = {head(), handler, uint32_t(id), action};
        return head() = ctx->esp.u32;
    }
    void act(uint32_t frame, Action action) { k.ptr<TestFrame>(frame)->action = action; }

    // The title calls an export: arguments and a return address on its stack. The kernel's functions of this folder take their arguments away.
    uint32_t call(std::string_view name, std::initializer_list<uint32_t> arguments, uint32_t back = kBack) {
        const uint32_t esp = ctx->esp.u32;
        for (const uint32_t* a = arguments.end(); a != arguments.begin();) x86::x86_push32(*ctx, ctx->base, *--a);
        x86::x86_push32(*ctx, ctx->base, back);
        x86::x86_call(*ctx, ctx->base, bridge.exports().address(loader::ordinal_of(name)));
        CHECK_EQ(ctx->esp.u32, esp);
        return ctx->eax.u32;
    }
    uint32_t record(uint32_t code, uint32_t flags = 0, std::initializer_list<uint32_t> parameters = {}) {
        const uint32_t at = k.allocate(sizeof(ExceptionRecord));
        ExceptionRecord& r = *k.ptr<ExceptionRecord>(at);
        r = {code, flags, 0, 0, uint32_t(parameters.size()), {}};
        std::copy(parameters.begin(), parameters.end(), r.Information);
        return at;
    }
    // Raises and says how it ended: the id of the frame that took it, '.' when it went on, '!' when nobody did (then the text is in `why`).
    std::string why;
    uint32_t address = 0, value = 0;
    char ends(const std::function<void()>& f) {
        const uint32_t esp = ctx->esp.u32;
        try { f(); return '.'; }
        catch (const Taken& t) { ctx->esp.u32 = esp; value = t.value; return t.id; }
        catch (const x86::GuestFault& e) { ctx->esp.u32 = esp; why = e.what(); address = e.address; std::printf("  stopped: %s\n", e.what()); return '!'; }
    }
    char raise(uint32_t code, uint32_t flags = 0) { return ends([&] { call("RtlRaiseException", {record(code, flags)}); }); }
    bool said(const std::string& text) const { for (const std::string& s : log) if (s.find(text) != std::string::npos) return true; return false; }

    static uint32_t handle(X86Context& ctx, uint32_t record, uint32_t frame, uint32_t context, uint32_t dispatcher) { return t_bed->answer(ctx, record, frame, context, dispatcher); }
    uint32_t answer(X86Context& c, uint32_t record, uint32_t frame, uint32_t context, uint32_t dispatcher) {
        CHECK(&c == ctx && (c.eflags & x86::X86_DF) == 0 && dispatcher > c.esp.u32 && word(dispatcher) == 0);
        ExceptionRecord& r = *k.ptr<ExceptionRecord>(record);
        const TestFrame f = *k.ptr<TestFrame>(frame);
        seen.push_back({char(f.id), r.Code, r.Flags});
        if (r.Flags & (kUnwinding | kExitUnwind)) {
            if (f.action == RaiseInUnwind) { act(frame, Search); call("RtlRaiseException", {this->record(0xE0000099)}, kUnwindBack); }
            return kContinueSearch;
        }
        look(r, *k.ptr<Context>(context));
        switch (Action(k.ptr<TestFrame>(frame)->action)) {                      // look() may have changed it
        case Continue: return kContinueExecution;
        case Repair: repair(*k.ptr<Context>(context)); return kContinueExecution;
        case Nonsense: return 7;
        case RaiseAnother: act(frame, Search); call("RtlRaiseException", {this->record(0xE0000055)}, kUnwindBack); return kContinueSearch;
        case Take: {
            const uint32_t ebp = c.ebp.u32, got = call("RtlUnwind", {frame, 0, record, 0x77}, kUnwindBack);
            CHECK(c.ebp.u32 == ebp && head() == frame);
            throw Taken{char(f.id), got};
        }
        default: return kContinueSearch;
        }
    }
};
using Calls = std::vector<Seen>;
inline bool same(const Calls& seen, const Calls& wanted) {
    if (seen == wanted) return true;
    for (const Seen& s : seen) std::printf("  %c %08X %X\n", s.id, unsigned(s.code), unsigned(s.flags));
    return false;
}

}  // namespace seh_test
