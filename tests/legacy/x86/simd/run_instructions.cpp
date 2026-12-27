// Each instruction of the list, recompiled from its bytes, against its helper: that the tool picks the right one, the right operands, and what stays of the destination.
// What the helpers compute is the matter of the other tests.
#include "instructions.hpp"
#include "run.hpp"

namespace simd_test {
using namespace simd_guest;
namespace {

void check(Run& r, const Instruction& i, bool memory, const Operands& o, size_t step) {
    const std::string name = (memory ? "memory_" : "register_") + std::string(i.name);
    Compare compare(name.c_str());
    for (size_t n = 0; n < o.d.size(); n += step) {
        r.put(kD, o.d[n]);
        r.put(kS, o.s[n]);
        r.call(name, {kD, n % 2 ? kS : kSecondView + kS});                                   // half of them through the second view of memory
        compare(o.d[n], o.s[n], r.get<X86Xmm>(kD), i.helper(o.d[n], o.s[n]), !i.integers);
        CHECK(same_bits(r.get<X86Xmm>(kS), o.s[n]));
    }
}

}  // namespace

void run_instructions(Run& r) {
    Operands lanes;
    Random random{10};
    for (int n = 0; n < 300; ++n) {
        X86Xmm d, s;
        for (X86Xmm* v : {&d, &s}) for (uint64_t& q : v->q) q = any_integer(random);
        if (n % 3 == 0) s.q[0] = random.below(70);
        lanes.d.push_back(d);
        lanes.s.push_back(s);
    }
    int forms = 0;
    for (const Instruction& i : instructions()) {
        for (const bool memory : {false, true}) {
            if (i.forms == (memory ? Register : Memory)) continue;
            check(r, i, memory, i.integers ? lanes : float_operands(), i.integers ? 1 : 61);
            ++forms;
        }
    }
    std::printf("  %d forms of %d instructions\n", forms, int(instructions().size()));

    for (const Shift& s : kShifts) {
        Compare compare(s.name);
        for (const uint64_t d : integers()) {
            r.put(kD, d);
            r.call("shift_" + std::string(s.name), {kD});
            uint32_t at = kD;
            for (const int count : kCounts) compare(d, uint64_t(count), r.get<uint64_t>(at += 8), s.helper(d, uint64_t(count)));
        }
    }
}

}  // namespace simd_test
