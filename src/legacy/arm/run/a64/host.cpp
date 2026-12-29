// A console with nothing around the processor: every answer that a console has to give is a stop that says what was asked.
#include "find.hpp"
#include "peek.hpp"
#include "nue_legacy/arm/a64/run.hpp"
#include "nue_legacy/arm/stop.hpp"

#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace nue::legacy::arm {
namespace {

using a64_run::where;

void svc(A64Context& c, uint32_t number) { stop("arm: system call 0x%x (called from %s), and nobody to answer it\n%s", number, where(c, c.x[30]).c_str(), a64_backtrace(c).c_str()); }
uint64_t read_register(A64Context& c, uint32_t which) {
    stop("arm: the guest reads the system register 0x%04x (called from %s), and nobody answers\n%s", which, where(c, c.x[30]).c_str(), a64_backtrace(c).c_str());
}
void write_register(A64Context& c, uint32_t which, uint64_t v) {
    stop("arm: the guest writes %llx to the system register 0x%04x (called from %s), and nobody takes it\n%s", static_cast<unsigned long long>(v), which, where(c, c.x[30]).c_str(),
         a64_backtrace(c).c_str());
}
uint64_t ticks(A64Context& c) { stop("arm: the guest reads the clock (called from %s), and the bridge gave none", where(c, c.x[30]).c_str()); }
void yield(A64Context& c) { c.attention = 0; }
void spin(A64Context&, uint64_t) {
#if defined(__x86_64__)
    _mm_pause();
#else
    __asm__ volatile("yield");
#endif
}

// What the recompiler has to be told so that a place becomes one where the guest can go. A place behind a call is where that call returns to: something came back to it
// although the function that made the call is over, or was never seen to wait there.
std::string option_for(const A64Context& c, uint64_t address) {
    uint64_t offset;
    const A64Module* const module = c.code ? a64_run::code_of(c)->module_at(address, &offset) : nullptr;
    if (!module) return "";
    uint32_t before = 0;
    const bool behind_a_call = offset >= 4 && a64_run::Peek().read(address - 4, &before, 4) && ((before & 0xFC000000) == 0x94000000 || (before & 0xFFFFFC1F) == 0xD63F0000);     // bl, blr
    char text[200];
    std::snprintf(text, sizeof text, behind_a_call ? ". It is behind a call: the options of %s want landing_points = [0x%llx]" :
                  ". When a function begins there, the options of %s want entries = [0x%llx]; when it is in the middle of one, landing_points", module->name, static_cast<unsigned long long>(offset));
    return text;
}
void stopped(A64Context& c, A64Stop why, uint64_t address, uint64_t what) {
    stop("arm: %s %s (%llx; called from %s)%s\n%s", a64_stop_name(why), where(c, address).c_str(), static_cast<unsigned long long>(what), where(c, c.x[30]).c_str(),
         why == A64Stop::NoFunction ? option_for(c, address).c_str() : "", a64_backtrace(c).c_str());
}
constexpr A64Host kHost = {&a64_run::find_in_code, &svc, &read_register, &write_register, &ticks, &yield, &spin, &stopped};

}  // namespace

const A64Host& a64_default_host() { return kHost; }
const char* a64_stop_name(A64Stop why) {
    switch (why) {
        case A64Stop::NoFunction: return "a call to a place where no translated code begins,";
        case A64Stop::Unimplemented: return "an instruction the recompiler does not translate, at";
        case A64Stop::Undefined: return "an undefined instruction at";
        case A64Stop::Breakpoint: return "a breakpoint at";
        case A64Stop::SwitchMiss: return "a jump table's target that the tool did not see, at";
        case A64Stop::BadReturn: return "a function that did not come back to its caller, called before";
        case A64Stop::BadCall: return "a call to an address that is no instruction,";
        case A64Stop::NoLanding: return "a jump into the middle of a function that does not run any more, to";
        case A64Stop::BadStack: return "a function that the host called came back with another stack pointer,";
    }
    return "a stop at";
}

}  // namespace nue::legacy::arm
