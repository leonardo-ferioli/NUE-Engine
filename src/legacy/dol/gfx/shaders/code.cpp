#include "shaders/code.hpp"

#include <algorithm>

namespace nue::legacy::dol::gx::shaders {
using namespace spirv;

static int32_t wrapped(uint32_t v) { return int32_t(v); }

Code::Code(ExecutionModel model) : model_(model) { m.capability(CapShader); }

Id Code::number(int32_t v) {
    const Id id = m.i32(v);
    known_[id] = v;
    if (v >= 0 && v <= 255) bytes_.insert(id);
    return id;
}
std::optional<int32_t> Code::known(Id v) const {
    const auto it = known_.find(v);
    return it == known_.end() ? std::nullopt : std::optional(it->second);
}

Id Code::add(Id a, Id b) {
    const auto x = known(a), y = known(b);
    if (x && y) return number(wrapped(uint32_t(*x) + uint32_t(*y)));
    if (x && !*x) return b;
    if (y && !*y) return a;
    return whole(OpIAdd, a, b);
}
Id Code::sub(Id a, Id b) {
    const auto x = known(a), y = known(b);
    if (x && y) return number(wrapped(uint32_t(*x) - uint32_t(*y)));
    if (a == b) return number(0);
    if (y && !*y) return a;
    return whole(OpISub, a, b);
}
Id Code::mul(Id a, Id b) {
    const auto x = known(a), y = known(b);
    if (x && y) return number(wrapped(uint32_t(*x) * uint32_t(*y)));
    if ((x && !*x) || (y && !*y)) return number(0);
    if (x && *x == 1) return b;
    if (y && *y == 1) return a;
    return whole(OpIMul, a, b);
}
Id Code::band(Id a, int32_t mask) {
    if (const auto x = known(a)) return number(*x & mask);
    if (!mask) return number(0);
    return whole(OpBitwiseAnd, a, m.i32(mask));
}
Id Code::shl(Id a, uint32_t n) {
    if (!n) return a;
    if (const auto x = known(a)) return number(wrapped(uint32_t(*x) << n));
    return whole(OpShiftLeftLogical, a, m.u32(n));
}
Id Code::shr(Id a, uint32_t n) {
    if (!n) return a;
    if (const auto x = known(a)) return number(*x >> n);
    const Id r = whole(OpShiftRightArithmetic, a, m.u32(n));
    return bytes_.contains(a) ? is_byte(r) : r;
}
Id Code::clamp(Id a, int32_t low, int32_t high) {
    if (const auto x = known(a)) return number(std::clamp(*x, low, high));
    if (low <= 0 && high >= 255 && bytes_.contains(a)) return a;
    const Id r = ext(GSClamp, t_whole(), {a, m.i32(low), m.i32(high)});
    return low >= 0 && high <= 255 ? is_byte(r) : r;
}
Id Code::byte(Id a) { return bytes_.contains(a) ? a : is_byte(band(a, 255)); }

std::optional<bool> Code::known_truth(Id v) {
    if (v == truth(true)) return true;
    if (v == truth(false)) return false;
    return std::nullopt;
}
Id Code::equal(Id a, Id b) {
    const auto x = known(a), y = known(b);
    if (x && y) return truth(*x == *y);
    if (a == b) return truth(true);
    return m.pure(OpIEqual, m.t_bool(), {a, b});
}
Id Code::greater(Id a, Id b) {
    const auto x = known(a), y = known(b);
    if (x && y) return truth(*x > *y);
    if (a == b) return truth(false);
    return m.pure(OpSGreaterThan, m.t_bool(), {a, b});
}
Id Code::choose(Id type, Id condition, Id yes, Id no) {
    if (yes == no) return yes;
    if (const auto c = known_truth(condition)) return *c ? yes : no;
    const Id r = m.pure(OpSelect, type, {condition, yes, no});
    return bytes_.contains(yes) && bytes_.contains(no) ? is_byte(r) : r;
}

Id Code::ext(uint32_t function, Id type, std::initializer_list<Id> operands) {
    Module::Words key{function, type};
    key.insert(key.end(), operands.begin(), operands.end());
    auto [it, fresh] = functions_.try_emplace(std::move(key), 0);
    if (fresh) it->second = m.ext(function, type, operands);
    return it->second;
}

Id Code::input(uint32_t location, Id type) {
    Id& value = inputs_[location];
    if (!value) {
        const Id variable = m.global(Input, type);
        m.decorate(variable, {DecLocation, location});
        value = m.pure(OpLoad, type, {variable});
    }
    return value;
}
Id Code::builtin_input(BuiltIn what, Id type) {
    Id& value = builtins_[what];
    if (!value) {
        const Id variable = m.global(Input, type);
        m.decorate(variable, {DecBuiltIn, what});
        value = m.pure(OpLoad, type, {variable});
    }
    return value;
}
Id Code::output(uint32_t location, Id type) {
    const Id variable = m.global(Output, type);
    m.decorate(variable, {DecLocation, location});
    return variable;
}
Id Code::second_output(uint32_t location, Id type) {
    const Id variable = output(location, type);
    m.decorate(variable, {DecIndex, 1});
    return variable;
}
Id Code::builtin_output(BuiltIn what, Id type) {
    const Id variable = m.global(Output, type);
    m.decorate(variable, {DecBuiltIn, what});
    return variable;
}

void Code::uniforms(uint32_t binding, std::span<const UniformMember> members) {
    Module::Words types;
    for (const UniformMember& u : members) {
        const Id vectors = m.own_type(OpTypeArray, {u.whole ? t_whole(4) : t_real(4), m.u32(u.vectors)});
        m.decorate(vectors, {DecArrayStride, 16});
        whole_members_[uint32_t(types.size())] = u.whole;
        types.push_back(vectors);
    }
    const Id block = m.own_type(OpTypeStruct, types);
    m.decorate(block, {DecBlock});
    for (uint32_t i = 0; i < members.size(); ++i) m.decorate_member(block, i, {DecOffset, members[i].offset});
    block_ = m.global(Uniform, block);
    m.decorate(block_, {DecDescriptorSet, 0});
    m.decorate(block_, {DecBinding, binding});
}
Id Code::uniform_at(uint32_t member, Id index) {
    const Id type = whole_members_.at(member) ? t_whole(4) : t_real(4);
    const Id pointer = m.pure(OpAccessChain, m.t_ptr(Uniform, type), {block_, m.i32(int32_t(member)), index});
    return m.pure(OpLoad, type, {pointer});
}

}  // namespace nue::legacy::dol::gx::shaders
