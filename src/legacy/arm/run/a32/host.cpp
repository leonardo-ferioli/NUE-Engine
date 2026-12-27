// A machine that has nothing around the processor: what is asked of it stops with a sentence, the registers and the calls that wait.
#include "text.hpp"
#include "nue_legacy/arm/stop.hpp"

namespace nue::legacy::arm {
namespace {
A32Function find(A32Context& c, uint32_t key) { return c.code ? static_cast<const A32Code*>(c.code)->find(key) : nullptr; }
void svc(A32Context& c, uint8_t*, uint32_t number) { stop("arm: system call 0x%x before %08x, and nobody to answer it\n%s", number, c.r[15], a32_backtrace(c).c_str()); }
void poll(A32Context& c, uint8_t*) { c.budget = INT32_MAX; }
uint32_t read(A32Context& c, uint32_t a, uint32_t bytes) {
    stop("arm: a load of %u bytes at %08x, where there is nothing (r14 %08x)\n%s", bytes, a, c.r[14], a32_backtrace(c).c_str());
}
void write(A32Context& c, uint32_t a, uint32_t v, uint32_t bytes) {
    stop("arm: a store of %u bytes (%x) at %08x, where there is nothing (r14 %08x)\n%s", bytes, v, a, c.r[14], a32_backtrace(c).c_str());
}
uint32_t coprocessor_read(A32Context& c, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) {
    stop("arm: the guest reads coprocessor %u, register c%u, c%u (%u, %u), and nobody answers\n%s", cp, crn, crm, op1, op2, a32_backtrace(c).c_str());
}
void coprocessor_write(A32Context& c, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t v) {
    stop("arm: the guest writes %08x to coprocessor %u, register c%u, c%u (%u, %u), and nobody takes it\n%s", v, cp, crn, crm, op1, op2, a32_backtrace(c).c_str());
}
void miss(A32Context& c, uint8_t* base, uint32_t key) { stop("%s\n%s", a32_miss_text(c, base, key).c_str(), a32_backtrace(c).c_str()); }
void stopped(A32Context& c, A32Stop why, uint32_t address, uint32_t what) {
    stop("arm: %s %s (%x; r14 %08x)\n%s", a32_stop_name(why), a32_where(c, address).c_str(), what, c.r[14], a32_backtrace(c).c_str());
}
constexpr A32Host kHost = {&find, &svc, &poll, &read, &write, &coprocessor_read, &coprocessor_write, nullptr, nullptr, &miss, &stopped, nullptr, nullptr};
}  // namespace

const A32Host& a32_default_host() { return kHost; }
const char* a32_stop_name(A32Stop why) {
    switch (why) {
        case A32Stop::NoFunction: return "a call to an address without a function,";
        case A32Stop::Unimplemented: return "an instruction the recompiler does not translate, at";
        case A32Stop::Undefined: return "an undefined instruction at";
        case A32Stop::SwitchMiss: return "an index outside the jump table at";
        case A32Stop::BadAlignment: return "an access that this processor refuses, at";
    }
    return "a stop at";
}

}  // namespace nue::legacy::arm
