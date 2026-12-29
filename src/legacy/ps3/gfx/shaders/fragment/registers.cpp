#include "shaders/fragment/registers.hpp"

namespace nue::legacy::ps3::rsx::shaders::fragment {
using namespace spirv;

void Registers::uses(uint32_t n, bool half) { use_[half ? n / 2 : n] |= half ? Half : Full; }

void Registers::plan(const std::vector<Instruction>& program) {
    for (const Instruction& in : program) {
        if (is_flow(in.op)) continue;
        const uint32_t read = sources_read(in.op);
        for (uint32_t i = 0; i < 3; ++i) if ((read >> i & 1) && in.source[i].kind == Kind::Temp) uses(in.source[i].index, in.source[i].half);
        if (!in.no_destination && in.mask) uses(in.destination, in.destination_half);
        // Packed bits are no numbers: as floats some of them would be NaNs, whose bits a graphics card may change.
        if (is_pack(in.op) && !in.no_destination && !in.destination_half) use_[in.destination] |= Bits;
        if (is_unpack(in.op) && in.source[0].kind == Kind::Temp && !in.source[0].half) use_[in.source[0].index] |= Bits;
    }
}

Id Registers::variable(uint32_t n, uint32_t which) {
    Id& v = variables_[n][which];
    if (!v) v = w_.register_of(as_words(n) ? w_.uints() : w_.floats());
    return v;
}

Id Registers::read(uint32_t n, bool half) {
    if (!half) return as_words(n) ? w_.from_bits(read_bits(n)) : w_.load(w_.floats(), variable(n, 0));
    const uint32_t whole = n / 2, second = n % 2;
    if (!as_words(whole)) return w_.load(w_.floats(), variable(whole, 1 + second));
    const Id words = read_bits(whole);
    const auto pair = [&](uint32_t i) { return w_.ext(GUnpackHalf2x16, w_.floats(2), {w_.extract(w_.t_uint(), words, second * 2 + i)}); };
    const Id low = pair(0), high = pair(1);
    return w_.shuffle(w_.floats(), low, high, 2, {0, 1, 2, 3});
}

Id Registers::read_bits(uint32_t n) { return as_words(n) ? w_.load(w_.uints(), variable(n, 0)) : w_.bits_of(read(n, false)); }

void Registers::write_variable(Id variable, Id type, Id value, uint32_t mask, Id pass) {
    if (!mask) return;
    if (mask == 15 && !pass) { w_.store(variable, value); return; }
    const Id before = w_.load(type, variable);
    if (pass) value = w_.pure(OpSelect, type, {pass, value, before});
    w_.store(variable, w_.merge(type, before, value, mask));
}

void Registers::write(uint32_t n, bool half, Id value, uint32_t mask, Id pass) {
    if (!mask) return;
    if (!half) {
        if (as_words(n)) write_bits(n, w_.bits_of(value), mask, pass);
        else write_variable(variable(n, 0), w_.floats(), value, mask, pass);
        return;
    }
    const uint32_t whole = n / 2, second = n % 2;
    if (!as_words(whole)) { write_variable(variable(whole, 1 + second), w_.floats(), value, mask, pass); return; }
    if (mask != 15 || pass) {
        const Id before = read(n, true);
        if (pass) value = w_.choose(pass, value, before);
        value = w_.merge(before, value, mask);
    }
    const auto pack = [&](uint32_t from) { return w_.ext(GPackHalf2x16, w_.t_uint(), {w_.shuffle(w_.floats(2), value, value, 4, {from, from + 1})}); };
    const Id low = pack(0), high = pack(2), both = w_.construct(w_.uints(), {low, high, low, high});
    write_variable(variable(whole, 0), w_.uints(), both, second ? 12 : 3, 0);
}

void Registers::write_bits(uint32_t n, Id value, uint32_t mask, Id pass) {
    if (as_words(n)) write_variable(variable(n, 0), w_.uints(), value, mask, pass);
    else write(n, false, w_.from_bits(value), mask, pass);
}

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
