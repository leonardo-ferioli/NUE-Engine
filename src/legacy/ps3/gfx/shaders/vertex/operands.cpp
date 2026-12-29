// What an instruction reads and where its results go.
#include "shaders/vertex/translator.hpp"

namespace nue::legacy::ps3::rsx::shaders::vertex {
using namespace spirv;

Id Translator::temp(uint32_t n) {
    Id& variable = temps_[n];
    if (!variable) variable = w_.register_of(w_.floats());
    return variable;
}
Id Translator::output(uint32_t n) {
    if (n > 15) fail("output register " + std::to_string(n));
    Id& variable = outputs_[n];
    if (!variable) variable = w_.register_of(w_.floats(), w_.number(0, 0, 0, 1));
    return variable;
}
Id Translator::address_register(uint32_t n) {
    Id& variable = address_.at(n);
    if (!variable) variable = w_.register_of(w_.ints());
    return variable;
}
Id Translator::condition_register(uint32_t n) {
    Id& variable = condition_.at(n);
    if (!variable) variable = w_.register_of(w_.floats());
    return variable;
}

Id Translator::address(const Instruction& in, int32_t offset) {
    const Id component = w_.extract(w_.t_int(), w_.load(w_.ints(), address_register(in.address_register)), in.address_component);
    return offset ? w_.pure(OpIAdd, w_.t_int(), {component, w_.i32(offset)}) : component;
}

Id Translator::attribute(const Instruction& in) {
    if (!attribute_array_) {
        Id& variable = attributes_[in.input];
        if (!variable) variable = w_.register_of(w_.floats());
        return w_.load(w_.floats(), variable);
    }
    Id index = w_.u32(in.input);
    if (in.input_indexed) index = w_.pure(OpBitwiseAnd, w_.t_uint(), {w_.pure(OpBitcast, w_.t_uint(), {address(in, in.input)}), w_.u32(15)});
    return w_.load(w_.floats(), w_.at(Private, w_.floats(), attribute_array_, {index}));
}

// The console holds 468 constants. Behind them is nothing: a read gives 0, and an index goes round at 512.
Id Translator::constant_of(const Instruction& in) {
    if (!in.constant_indexed) return in.constant < kConstants ? resources_.uniform(Constants, w_.u32(in.constant)) : w_.number(0);
    const Id index = w_.pure(OpBitwiseAnd, w_.t_uint(), {w_.pure(OpBitcast, w_.t_uint(), {address(in, in.constant)}), w_.u32(kSlots - 1)});
    const Id value = resources_.uniform(Constants, w_.ext(GUMin, w_.t_uint(), {index, w_.u32(kConstants - 1)}));
    return w_.choose(w_.spread_bool(w_.pure(OpULessThan, w_.t_bool(), {index, w_.u32(kConstants)})), value, w_.number(0));
}

Id Translator::source(const Instruction& in, uint32_t n) {
    const Source& s = in.source[n];
    Id v = 0;
    switch (s.kind) {
        case Kind::Temp: v = w_.load(w_.floats(), temp(s.temp)); break;
        case Kind::Input: v = attribute(in); break;
        case Kind::Constant: v = constant_of(in); break;
        case Kind::None: fail("source " + std::to_string(n) + " has type 0");
    }
    v = w_.swizzle(v, s.swizzle);
    if (s.absolute) v = w_.absolute(v);
    return s.negate ? w_.negate(v) : v;
}

Id Translator::condition(const Instruction& in) {
    return w_.meets(w_.swizzle(w_.load(w_.floats(), condition_register(in.condition_register)), in.condition_swizzle), in.condition);
}

void Translator::write_masked(Id variable, Id type, Id value, uint32_t mask, Id pass) {
    if (!mask) return;
    if (mask == 15 && !pass) { w_.store(variable, value); return; }
    const Id before = w_.load(type, variable);
    if (pass) value = w_.pure(OpSelect, type, {pass, value, before});
    w_.store(variable, w_.merge(type, before, value, mask));
}

namespace {
bool is_active(const Instruction& in, bool vector) { return vector ? in.vector != Vector::NOP : in.scalar != Scalar::NOP && flow(in) == Flow::None; }
bool goes_nowhere(const Instruction& in, bool vector) {
    return (vector ? in.vector_temp : in.scalar_temp) == kNoTemp && (in.output == kNoOutput || in.output_from_vector != vector);
}
// Which of the two units a condition register gets its value from. An operation without a destination can only be there for it.
bool sets_condition(const Instruction& in, bool vector) {
    if (goes_nowhere(in, vector)) return true;
    if (!in.updates) return false;
    if (!is_active(in, !vector)) return true;
    return vector && !goes_nowhere(in, false);
}
}  // namespace

void Translator::write(const Instruction& in, Id value, bool vector, Id pass) {
    const uint32_t mask = vector ? in.vector_mask : in.scalar_mask, to = vector ? in.vector_temp : in.scalar_temp;
    if (in.saturate) value = saturate(w_, value);
    if (to != kNoTemp) write_masked(temp(to), w_.floats(), value, mask, pass);
    if (in.output != kNoOutput && in.output_from_vector == vector) write_masked(output(in.output), w_.floats(), value, mask, pass);
    if (sets_condition(in, vector)) write_masked(condition_register(in.condition_register), w_.floats(), value, mask, pass);
}

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
