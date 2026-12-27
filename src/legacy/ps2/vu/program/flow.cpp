// The loop: one pair after the other, its branches, its end.
#include "nue/core.h"
#include "program/interpreter.hpp"

namespace nue::legacy::ps2::vu {

void Interpreter::take_apart(Step& s, uint32_t at) {
    s.i = decode(unit_.code().data() + at);
    // No program of a game should come here: the code is not what it was meant to be, or the start is wrong. The console does something that nobody has written down; here such a half does nothing.
    if (s.i.upper == Upper::unknown) nue_log_write(NUE_LOG_WARN, "ps2.vu", nullptr, 0, "unit %u: %08X at %04X is no instruction of the upper half; it is passed over", unit_.number(), s.i.upper_word, at);
    if (s.i.lower == Lower::unknown) nue_log_write(NUE_LOG_WARN, "ps2.vu", nullptr, 0, "unit %u: %08X at %04X is no instruction of the lower half; it is passed over", unit_.number(), s.i.lower_word, at);
    if (unit_.number() == 0 && only_unit1(s.i.lower)) {
        nue_log_write(NUE_LOG_WARN, "ps2.vu", nullptr, 0, "unit 0: %s at %04X is an instruction of unit 1; it is passed over", name(s.i.lower), at);
        Instruction upper = decode(kLowerNop, s.i.upper_word);
        upper.lower_word = s.i.lower_word;
        s.i = upper;
    }
    s.upper = upper_function(s.i);
    s.lower = lower_function(s.i);
    s.ready = true;
}

void Interpreter::begin_kick(Core& c) {
    const uint32_t quadword = c.kick;
    c.kick = Core::kNoKick;
    c.time.kicked(packet_quadwords(c.data, quadword));
    if (unit_.kick) unit_.kick(quadword);
    else if (!kick_missed_) {
        kick_missed_ = true;
        nue_log_write(NUE_LOG_WARN, "ps2.vu", nullptr, 0, "unit %u: XGKICK at quadword %03X, and nobody takes graphics packets (VectorUnit::kick)", unit_.number(), quadword);
    }
}

uint32_t Interpreter::run(uint32_t start, uint32_t limit) {
    prepare();
    VuRegisters& r = unit_.registers;
    const std::span<uint8_t> data = unit_.data();
    VuRegisters* const window = unit_.number() != 0 ? nullptr : unit_.unit1 ? &unit_.unit1->registers : &nobody_;
    const uint32_t code_bytes = uint32_t(unit_.code().size()), mask = code_bytes - 1;
    Core c{r, DataMemory{data.data(), uint32_t(data.size() / 16), window}, Timing(r), unit_.number(), unit_.top, unit_.itop, code_bytes};
    c.at = start;
    c.after = (start + 8) & mask;
    for (bool last = false;;) {
        const Step& s = step(c.at);
        const Instruction& i = s.i;
        c.time.issue(i);
        if (c.time.cycles() > limit) [[unlikely]] unit_.never_ends(c.at);
        c.target = (c.after + 8) & mask;

        // The packet of an XGKICK begins with the pair after it, and has what that pair stores
        const bool kicking = c.kick != Core::kNoKick;
        if (kicking && i.lower == Lower::xgkick) begin_kick(c);
        if (!i.conflict) [[likely]] {
            // Nothing that the upper half writes is read by the lower one, except flags and Q, whose old values Timing has
            if (s.upper) s.upper(c, i);
            if (s.lower) s.lower(c, i);
        } else {
            const Vec4 before = r.vf[i.fd];
            s.upper(c, i);
            const Vec4 result = r.vf[i.fd];
            r.vf[i.fd] = before;
            if (s.lower) s.lower(c, i);
            r.vf[i.fd] = result;
        }
        if (kicking && i.lower != Lower::xgkick) begin_kick(c);

        c.at = c.after;
        c.after = c.target;
        if (const uint32_t stop = i.upper_word & unit_.stops) {
            unit_.stopped = stop;
            break;
        }
        if (last) break;
        last = i.end;
    }
    if (c.kick != Core::kNoKick) begin_kick(c);
    unit_.set_next(c.at);
    return uint32_t(c.time.finish());
}

}  // namespace nue::legacy::ps2::vu
