// The machine around the guest: what a kernel does for exceptions, as far as these scenes go. It walks the chain at fs:[0], calls each handler, and obeys the answer. As on
// the console, unwind returns to its caller, whatever address it was given, and destroys ebx, esi and edi.
#pragma once
#include "guest.h"

#include "legacy/x86/guest_host.hpp"
#include "nue_test.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

namespace exceptions_test {
using namespace x86_test;

inline constexpr uint32_t kNone = 0xFFFFFFFF;
inline constexpr uint32_t kTaken = 0xE0000001, kGoOn = 0xE0000002, kAny = 0xE0000003;       // as in guest.hpp

struct Unhandled { uint32_t code, address; };                                   // no frame took it

class Kernel final : public Machine {
public:
    int raised = 0;                                                             // exceptions so far
    int held = 0, taken = 0;                                                    // what the host function `host` holds now, and how often it took it

    // A fault that the generated code found.
    void raise(X86Context& ctx, uint32_t address, uint32_t status) override { dispatch(ctx, status, 0, address, 0, 0); }

    // How deep the host's stack is at the exceptions and marks of a scene with many rounds. It may not depend on the round.
    void begin_rounds() { rounds_ = 0; }
    bool stack_stays() const {
        if (rounds_ > kFirst && deepest_ + 1024 > early_) return true;
        std::printf("  %d rounds, the last ones %lld bytes deeper than the first\n", rounds_, static_cast<long long>(early_) - static_cast<long long>(deepest_));
        return false;
    }

    static void raise_exception(X86Context& ctx, uint32_t code, uint32_t flags, uint32_t count, uint32_t parameters) {
        Kernel& k = *static_cast<Kernel*>(ctx.machine);
        k.dispatch(ctx, code, flags, x86_ram_load<uint32_t>(ctx.base, ctx.esp.u32), count, parameters);
    }
    static uint32_t unwind(X86Context& ctx, uint32_t target, uint32_t place, uint32_t record, uint32_t value);
    static uint32_t host(X86Context& ctx, uint32_t routine);
    static void mark(X86Context& ctx) { static_cast<Kernel*>(ctx.machine)->measure(); }

private:
    static constexpr int kFirst = 20;                                           // these say how deep a round goes: the function itself, and its places
    int rounds_ = 0;
    uintptr_t early_ = 0, deepest_ = 0;

    [[gnu::noinline]] void measure() {
        volatile char here = 0;
        (void)here;
        const uintptr_t at = reinterpret_cast<uintptr_t>(&here);
        if (++rounds_ == 1) early_ = at;
        if (rounds_ <= kFirst) deepest_ = early_ = std::min(early_, at);
        else deepest_ = std::min(deepest_, at);
    }
    void dispatch(X86Context& ctx, uint32_t code, uint32_t flags, uint32_t address, uint32_t count, uint32_t parameters);
};

struct Bed : GuestHost {
    Kernel kernel;

    bool begin(const std::string& folder);
    // As a caller of the compiler does: arguments on the stack, removed afterwards. Checks what the function has to keep, its own frame at fs:[0] included.
    uint32_t run(const std::string& name, std::initializer_list<uint32_t> arguments);
    std::vector<uint32_t> log();                                                // what the scene wrote, and forgets it
    void recover();                                                             // after a scene that a C++ exception left
    uint32_t at(const char* label) const { return labels.at(label); }
};

void run_except(Bed& g);
void run_finally(Bed& g);
void run_retry(Bed& g);
void run_recursive(Bed& g);
void run_inside(Bed& g);
void run_divide(Bed& g);
void run_abandon(Bed& g);
void run_catch(Bed& g);
void run_nested(Bed& g);
void run_rounds(Bed& g);
void run_longjmp(Bed& g);
void run_longjmp_loops(Bed& g);

}  // namespace exceptions_test
