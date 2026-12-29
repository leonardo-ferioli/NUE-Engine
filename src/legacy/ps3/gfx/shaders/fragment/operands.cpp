// What an instruction reads, and what happens to its result on the way to a register.
#include "shaders/fragment/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

Id Translator::condition_register(uint32_t n) {
    Id& variable = condition_.at(n);
    if (!variable) variable = w_.register_of(w_.floats());
    return variable;
}

Id Translator::condition(const Instruction& in) {
    return w_.meets(w_.swizzle(w_.load(w_.floats(), condition_register(in.condition_tested)), in.condition_swizzle), in.condition);
}

Id Translator::source(const Instruction& in, uint32_t n) {
    const Source& s = in.source[n];
    Id v = 0;
    switch (s.kind) {
        case Kind::Temp: v = registers_.read(s.index, s.half); break;
        case Kind::Input: v = input(in); break;
        case Kind::Constant: v = resources_.uniform(Constants, w_.u32(constants_.at(in.constant_slot))); break;
        case Kind::None: fail("source " + std::to_string(n) + " in slot " + std::to_string(in.slot) + " has type 3");
    }
    v = w_.swizzle(v, s.swizzle);
    if (s.precision == uint8_t(Precision::Saturate)) v = saturate(w_, v);
    if (s.absolute) v = w_.absolute(v);
    switch (s.precision) {
        case 0: case 4: case 5: break;
        case uint8_t(Precision::Half): v = to_half(w_, v); break;
        case uint8_t(Precision::Fixed12): v = limit(w_, v, 2); break;
        case uint8_t(Precision::Fixed9): v = limit(w_, v, 1); break;
        default: fail("source precision " + std::to_string(s.precision) + " in slot " + std::to_string(in.slot));
    }
    return s.negate ? w_.negate(v) : v;
}

Id Translator::source_bits(const Instruction& in, uint32_t n) {
    const Source& s = in.source[n];
    if (s.kind == Kind::Temp && !s.half && !s.absolute && !s.negate && s.precision == 0) return w_.extract(w_.t_uint(), registers_.read_bits(s.index), s.swizzle[0]);
    return w_.bits_of(w_.part(source(in, n), 0), 1);
}

Id Translator::adjust(const Instruction& in, Id v) {
    static constexpr float kScales[8] = {1, 2, 4, 8, 0, 0.5f, 0.25f, 0.125f};
    if (in.expands && is_texture(in.op)) v = w_.subtract(w_.multiply(v, w_.number(2)), w_.number(1));
    if (in.scale) {
        if (in.scale == 4) fail("result scale 4 in slot " + std::to_string(in.slot));
        v = w_.multiply(v, w_.number(kScales[in.scale]));
    }
    bool halved = false;
    if (in.saturate) v = saturate(w_, v);
    else if (in.precision == Precision::Fixed12) v = limit(w_, v, 2);
    else if (in.precision == Precision::Fixed9) v = limit(w_, v, 1);
    if (in.precision == Precision::Half) { v = to_half(w_, v); halved = true; }
    return in.destination_half && !in.no_destination && !halved ? to_half(w_, v) : v;
}

void Translator::write(const Instruction& in, Id value, Id pass) {
    if (!in.no_destination) registers_.write(in.destination, in.destination_half, value, in.mask, pass);
    if (in.sets_condition) registers_.write_variable(condition_register(in.condition_written), w_.floats(), value, in.mask, pass);
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
