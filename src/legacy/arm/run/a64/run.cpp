#include "nue_legacy/arm/a64/run.hpp"
#include "nue_legacy/arm/a64/abi.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <cstring>
#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace nue::legacy::arm {
namespace {
A64Function find(A64Context& c, uint64_t target) { return c.code ? static_cast<const A64Code*>(c.code)->find(target) : nullptr; }
std::string where(const A64Context& c, uint64_t address) { return c.code ? static_cast<const A64Code*>(c.code)->describe(address) : std::to_string(address); }
void svc(A64Context& c, uint32_t number) { stop("arm: system call 0x%x (called from %s), and nobody to answer it", number, where(c, c.x[30]).c_str()); }
uint64_t read_register(A64Context& c, uint32_t which) { stop("arm: the guest reads the system register 0x%04x (called from %s), and nobody answers", which, where(c, c.x[30]).c_str()); }
void write_register(A64Context& c, uint32_t which, uint64_t v) {
    stop("arm: the guest writes %llx to the system register 0x%04x (called from %s), and nobody takes it", static_cast<unsigned long long>(v), which, where(c, c.x[30]).c_str());
}
uint64_t ticks(A64Context&) { stop("arm: the guest reads the clock, and the bridge gave none"); }
void yield(A64Context& c) { c.attention = 0; }
void spin(A64Context&, uint64_t) {
#if defined(__x86_64__)
    _mm_pause();
#else
    __asm__ volatile("yield");
#endif
}
void stopped(A64Context& c, A64Stop why, uint64_t address, uint64_t what) {
    stop("arm: %s %s (%llx; called from %s)", a64_stop_name(why), where(c, address).c_str(), static_cast<unsigned long long>(what), where(c, c.x[30]).c_str());
}
constexpr A64Host kHost = {&find, &svc, &read_register, &write_register, &ticks, &yield, &spin, &stopped};

// The host's flush-to-zero bits, as the register that has them. The host's rounding mode is left alone: simd.h turns it around single operations.
#if defined(__x86_64__)
constexpr uint64_t kFlush = 0x8040;
uint64_t host_control() { return _mm_getcsr(); }
void set_host_control(uint64_t v) { _mm_setcsr(uint32_t(v)); }
#else
constexpr uint64_t kFlush = 1u << 24;
uint64_t host_control() { uint64_t v; __asm__("mrs %0, fpcr" : "=r"(v)); return v; }
void set_host_control(uint64_t v) { __asm__("msr fpcr, %0" : : "r"(v)); }
#endif
void apply(const A64Context& c) {
    const uint64_t now = host_control(), wanted = (now & ~kFlush) | (c.fpcr >> 24 & 1 ? kFlush : 0);
    if (now != wanted) set_host_control(wanted);
}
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
    }
    return "a stop at";
}

void a64_set_fpcr(A64Context& c, uint64_t value) {
    c.fpcr = value & 0x07C00000;
    const bool directed = c.fpcr >> 22 & 3;                     // then every result takes the slow path of simd.h: no number passes a comparison with a NaN
    for (float& v : c.fp_th_s) v = directed ? __builtin_nanf("") : 0x1p-126f;
    for (double& v : c.fp_th_d) v = directed ? __builtin_nan("") : 0x1p-1022;
    apply(c);
}
void a64_clear(A64Context& c, const A64Host& host, A64Code& code) {
    std::memset(&c, 0, sizeof c);
    c.host = &host;
    c.code = &code;
    a64_set_fpcr(c, 0);
}

bool a64_start(A64Context& c, uint64_t entry) {
    const uint64_t control = host_control();
    apply(c);
    c.x[30] = kA64HostAddress;
    bool returned = true;
    try { a64_go(c, entry); } catch (const A64ThreadEnd&) { returned = false; }
    set_host_control(control);
    return returned;
}
void a64_enter(A64Context& c, uint64_t function) {
    const uint64_t control = host_control();
    apply(c);
    c.x[30] = kA64HostAddress;
    struct Back { uint64_t v; ~Back() { set_host_control(v); } } back{control};
    a64_go(c, function);
}
void a64_go(A64Context& c, uint64_t target) {
    if (const A64Function f = c.host->find(c, target)) return f(c);
    if (target & 3) c.host->stop(c, A64Stop::BadCall, target, target);
    if (c.code && static_cast<const A64Code*>(c.code)->resume_point(target)) throw A64Resume{target};
    c.host->stop(c, A64Stop::NoFunction, target, target);
}

A64HostMode::A64HostMode(A64Context& c) : c_(c), control_(host_control()) { if (control_ & kFlush) set_host_control(control_ & ~kFlush); }
A64HostMode::~A64HostMode() { apply(c_); }

}  // namespace nue::legacy::arm
