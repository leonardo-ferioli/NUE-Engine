#include "find.hpp"
#include "nue_legacy/arm/a64/run.hpp"

#include <cstring>

namespace nue::legacy::arm {
namespace {

// The processor in the guest's mode, and back in the one before when this ends, also by an exception.
class GuestMode {
public:
    explicit GuestMode(const A64Context& c) : before_(a64_mode::now()) { if (const uint64_t guest = a64_mode::guest(c); guest != before_) a64_mode::set(guest); }
    ~GuestMode() { if (a64_mode::now() != before_) a64_mode::set(before_); }
    GuestMode(const GuestMode&) = delete;
    GuestMode& operator=(const GuestMode&) = delete;
    uint64_t before() const { return before_; }
private:
    const uint64_t before_;
};

[[gnu::noinline]] void no_function(A64Context& c, uint64_t target) {
    if (target & 3) c.host->stop(c, A64Stop::BadCall, target, target);
    if (c.code && a64_run::code_of(c)->resume_point(target)) throw A64Resume{target};
    c.host->stop(c, A64Stop::NoFunction, target, target);
}

}  // namespace

void a64_set_fpcr(A64Context& c, uint64_t value) {
    c.fpcr = value & 0x07C00000;
    const bool directed = c.fpcr >> 22 & 3;                     // then every result takes the slow path of simd.h: no number passes a comparison with a NaN
    for (float& v : c.fp_th_s) v = directed ? __builtin_nanf("") : 0x1p-126f;
    for (double& v : c.fp_th_d) v = directed ? __builtin_nan("") : 0x1p-1022;
    if (const uint64_t guest = a64_mode::guest(c); a64_mode::now() != guest) a64_mode::set(guest);
}
void a64_clear(A64Context& c, const A64Host& host, A64Code& code) {
    std::memset(&c, 0, sizeof c);
    c.host = &host;
    c.code = &code;
    const GuestMode mode(c);                                    // the thread that prepares another one goes on in its own mode afterwards
    a64_mode::set_host(c, mode.before());
    a64_set_fpcr(c, 0);
}

bool a64_start(A64Context& c, uint64_t entry) {
    struct Back { A64Context& c; uint64_t control; ~Back() { c.host_control = control; } } const back{c, c.host_control};
    const GuestMode mode(c);
    a64_mode::set_host(c, mode.before());
    c.x[30] = kA64HostAddress;
    try { a64_go(c, entry); }
    catch (const A64ThreadEnd&) { return false; }
    catch (const A64Resume& r) { c.host->stop(c, A64Stop::NoLanding, r.target, c.x[31]); return false; }
    return true;
}
void a64_enter(A64Context& c, uint64_t function) {
    const GuestMode mode(c);
    const uint64_t link = c.x[30], sp = c.x[31];
    c.x[30] = kA64HostAddress;
    a64_go(c, function);
    if (c.x[31] != sp) [[unlikely]] c.host->stop(c, A64Stop::BadStack, function, c.x[31]);
    c.x[30] = link;
}

void a64_go(A64Context& c, uint64_t target) {
    if (const A64Function f = c.host->find(c, target)) [[likely]] {
        // The function takes this one's place on the host's stack, whatever the compiler was told about optimization. For that both have to have the same parameters. The
        // second one goes in a register that a function with one parameter does not look at.
        using Same = void (*)(A64Context&, uint64_t);
        [[clang::musttail]] return reinterpret_cast<Same>(reinterpret_cast<void*>(f))(c, target);
    }
    no_function(c, target);
}

}  // namespace nue::legacy::arm
