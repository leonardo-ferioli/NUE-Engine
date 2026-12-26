// A machine that has nothing around the processor: what is asked of it stops with a sentence.
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/arm/stop.hpp"

namespace nue::legacy::arm {
namespace {
A32Function find(A32Context& c, uint32_t key) { return c.code ? static_cast<const A32Code*>(c.code)->find(key) : nullptr; }
void svc(A32Context& c, uint8_t*, uint32_t number) { stop("arm: system call 0x%x before %08x, and nobody to answer it", number, c.r[15]); }
void poll(A32Context& c, uint8_t*) { c.budget = INT32_MAX; }
uint32_t read(A32Context& c, uint32_t a, uint32_t bytes) { stop("arm: a load of %u bytes at %08x, where there is nothing (r14 %08x)", bytes, a, c.r[14]); }
void write(A32Context& c, uint32_t a, uint32_t v, uint32_t bytes) { stop("arm: a store of %u bytes (%x) at %08x, where there is nothing (r14 %08x)", bytes, v, a, c.r[14]); }
uint32_t coprocessor_read(A32Context&, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2) {
    stop("arm: the guest reads coprocessor %u, register c%u, c%u (%u, %u), and nobody answers", cp, crn, crm, op1, op2);
}
void coprocessor_write(A32Context&, uint32_t cp, uint32_t op1, uint32_t crn, uint32_t crm, uint32_t op2, uint32_t v) {
    stop("arm: the guest writes %08x to coprocessor %u, register c%u, c%u (%u, %u), and nobody takes it", v, cp, crn, crm, op1, op2);
}
void miss(A32Context& c, uint8_t*, uint32_t key) {
    stop("arm: the guest goes to %08x (%s), and no translated code begins there (r14 %08x). Add it to `entries` of the recompiler's options", key & ~1u, key & 1 ? "thumb" : "arm", c.r[14]);
}
void stopped(A32Context& c, A32Stop why, uint32_t address, uint32_t what) { stop("arm: %s %08x (%x; r14 %08x)", a32_stop_name(why), address, what, c.r[14]); }
constexpr A32Host kHost = {&find, &svc, &poll, &read, &write, &coprocessor_read, &coprocessor_write, nullptr, nullptr, &miss, &stopped};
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
