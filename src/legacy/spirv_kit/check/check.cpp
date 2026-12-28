#include "check/check.hpp"

namespace nue::legacy::spirv::detail {
namespace {

// No function calls itself, not even by way of another: a shader has no stack for it.
void check_calls(const Program& p, uint32_t number, std::vector<uint8_t>& state) {
    if (state[number] == 2) return;
    state[number] = 1;
    const Routine& r = p.routines[number];
    for (const uint32_t i : r.calls) {
        const uint32_t callee = p.ids[r.code[i].args[0]].routine;
        if (state[callee] == 1) fail(r.code[i], "function " + p.show(p.routines[callee].id) + " calls itself");
        check_calls(p, callee, state);
    }
    state[number] = 2;
}

}  // namespace

void check(const Program& p) {
    check_interface(p);
    check_layouts(p);
    for (const Routine& r : p.routines) {
        check_code(p, r);
        check_flow(p, r);
    }
    check_capabilities(p);
    std::vector<uint8_t> state(p.routines.size());
    for (uint32_t i = 0; i < p.routines.size(); ++i) check_calls(p, i, state);
}

}  // namespace nue::legacy::spirv::detail
