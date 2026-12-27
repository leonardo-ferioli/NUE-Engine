#include "suites/a32/state.hpp"

#include <cstdio>

namespace arm_suite {

std::string difference(const State& is, const State& wanted, const Counts& counts) {
    std::string out;
    const auto compare = [&](const std::string& name, uint32_t a, uint32_t b) {
        if (a == b) return;
        char text[64];
        std::snprintf(text, sizeof text, "%s%s %08x, not %08x", out.empty() ? "" : ", ", name.c_str(), a, b);
        out += text;
    };
    for (uint32_t n = 0; n < 15; ++n) compare("r" + std::to_string(n), is.r[n], wanted.r[n]);
    const uint32_t aligned = thumb(wanted) ? ~1u : ~3u;             // where a jump goes: the low bits of the address do not count
    compare("pc", is.r[15] & aligned, wanted.r[15] & aligned);
    for (uint32_t n = 0; n < 7; ++n) compare("r" + std::to_string(8 + n) + " of fiq", is.fiq[n], wanted.fiq[n]);
    static constexpr const char* kModes[] = {"fiq", "svc", "abt", "irq", "und"};
    const uint32_t* const banks[] = {nullptr, is.svc, is.abt, is.irq, is.und};
    const uint32_t* const others[] = {nullptr, wanted.svc, wanted.abt, wanted.irq, wanted.und};
    for (uint32_t m = 1; m < 5; ++m) for (uint32_t n = 0; n < 2; ++n) compare("r" + std::to_string(13 + n) + " of " + kModes[m], banks[m][n], others[m][n]);
    compare("cpsr", is.cpsr & counts.cpsr, wanted.cpsr & counts.cpsr);
    for (uint32_t m = 0; m < 5; ++m) compare(std::string("spsr of ") + kModes[m], is.spsr[m] & counts.spsr, wanted.spsr[m] & counts.spsr);
    return out;
}

}  // namespace arm_suite
