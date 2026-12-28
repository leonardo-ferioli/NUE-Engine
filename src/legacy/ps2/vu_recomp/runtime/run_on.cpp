// The rest of a program that has left its translation (code.hpp): one pair after the other, as vu/program/flow.cpp runs them, with the pipelines and values that the translation had at that place.
#include "runtime/halves.hpp"
#include "runtime/jumps.hpp"

namespace nue::legacy::ps2::vu_recomp {

uint32_t run_on(VectorUnit& unit, VuRegisters r, Flight f, const TranslatedProgram& program, const Way& way) {
    const std::span<const uint8_t> code = unit.code();
    const std::span<uint8_t> data = unit.data();
    VuRegisters* const window = unit.number() != 0 ? nullptr : unit.unit1 ? &unit.unit1->registers : &nobody();
    Leaving p{r, f, DataMemory{data.data(), uint32_t(data.size() / 16), window}, unit.number(), unit.top, unit.itop, uint32_t(code.size() - 1)};
    p.at = way.at;
    p.after = way.jump ? f.after : way.after;
    p.state = way.state;
    if (way.jump) unknown_jump(program, unit.number(), way.at, p.after);

    const auto send = [&] {
        unit.registers = p.r;
        p.f.kick_end = begin_packet(unit, p.memory, p.f.packet, p.f.kick_begin);
    };
    const auto hold = [&](unsigned cycles) {
        Arrivals arrivals;
        p.state.wait(cycles, arrivals);
        p.arrive(arrivals);
    };
    if (f.wait) hold(std::min(f.wait, 255u));

    const uint64_t limit = unit.limit();
    for (bool last = way.last;;) {
        const Instruction i = understood(p.unit, code.data() + p.at);
        const bool kicking = p.state.kicked;
        // The pair after XGKICK begins when the packet before that one is gone
        if (kicking && p.f.kick_end > p.f.t + p.state.cycles_to(i)) {
            hold(unsigned(std::min<uint64_t>(p.f.kick_end - p.f.t - 1, 255)));
            p.f.t = p.f.kick_end - 1;
        }
        Arrivals arrivals;
        p.f.t += p.state.begin(i, arrivals);
        p.arrive(arrivals);
        if (p.f.t > limit) [[unlikely]] {
            unit.registers = p.r;
            unit.never_ends(p.at);
        }
        p.target = (p.after + 8) & p.code_mask;

        if (kicking && i.lower == Lower::xgkick) send();
        const Vec4 before = p.r.vf[i.fd];
        upper_half(p, i);
        const Vec4 result = p.r.vf[i.fd];
        if (i.conflict) p.r.vf[i.fd] = before;
        lower_half(p, i);
        if (i.conflict) p.r.vf[i.fd] = result;
        if (kicking && i.lower != Lower::xgkick) send();
        p.state.execute(i);

        p.at = p.after;
        p.after = p.target;
        if (last) break;
        last = i.end;
    }
    if (p.state.kicked) send();
    unit.set_next(p.at);
    Arrivals arrivals;
    const unsigned rest = p.state.finish(arrivals);
    p.arrive(arrivals);
    land(p.r, p.f);
    unit.registers = p.r;
    return uint32_t(p.f.t - 1 + rest);
}

}  // namespace nue::legacy::ps2::vu_recomp
