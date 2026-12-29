#include "fragment/combiners.hpp"

#include "fragment/layout.hpp"

namespace nue::legacy::xbox::gfx::frag {
namespace {

struct Registers {
    std::array<Val, 16> color, alpha;                               // 3 components, and 1
    void set(uint32_t n, Val v) { color[n] = pick(v, {0, 1, 2}); alpha[n] = v[3]; }
};

Val positive(Val v) { return greatest(v, v.code->number(0, v.size)); }

// What an operand does with a register: the first two are for numbers from 0 to 1, the next four undo or do the packing of a signed number, the last two leave it alone.
Val mapped(Val v, uint32_t mapping) {
    switch (mapping) {
        case 0: return positive(v);
        case 1: return -limit(v, 0, 1) + 1.0f;
        case 2: return positive(v) * 2.0f - 1.0f;
        case 3: return positive(v) * -2.0f + 1.0f;
        case 4: return positive(v) - 0.5f;
        case 5: return -positive(v) + 0.5f;
        case 6: return v;
        default: return -v;
    }
}
Val color_of(const Registers& r, const Operand& o) { return mapped(o.alpha ? spread(r.alpha[o.from], 3) : r.color[o.from], o.mapping); }
Val alpha_of(const Registers& r, const Operand& o) { return mapped(o.alpha ? r.alpha[o.from] : r.color[o.from][2], o.mapping); }

struct Products { Val ab, cd, sum; };

// The sum has room above 1 until its bias and scale are applied; then every result ends between -1 and 1.
Products multiply(const Results& out, const std::array<Val, 4>& in, Cond second) {
    const auto product = [](Val a, Val b, bool as_dot) { return as_dot ? spread(dot(a, b), a.size) : a * b; };
    const auto ended = [&](Val v) {
        if (out.bias != 0) v = v + out.bias;
        if (out.scale != 1) v = v * out.scale;
        return limit(v, -1, 1);
    };
    const Val ab = product(in[0], in[1], out.dot_ab), cd = product(in[2], in[3], out.dot_cd);
    return {ended(ab), ended(cd), out.sum ? ended(out.mux ? select(second, cd, ab) : ab + cd) : Val{}};
}

// A register that two or three results name gets C * D, on the console also where C * D itself was to be dropped.
Val written(const Results& out, const Products& p, uint32_t reg) {
    const bool ab = out.ab == reg, cd = out.cd == reg, sum = out.sum == reg;
    if (cd || (ab && sum)) return p.cd;
    return ab ? p.ab : p.sum;
}
bool is_written(const Results& out, uint32_t reg) { return out.ab == reg || out.cd == reg || out.sum == reg; }

// Whether the sum's place takes C * D: spare 0's alpha is at least one half, or its byte is odd.
Cond second_product(const Registers& r, bool high) {
    const Val alpha = r.alpha[kRegSpare0];
    if (high) return alpha >= 0.5f;
    const Val byte = round_down(alpha * 255.0f + 0.5f);
    return byte - round_down(byte * 0.5f) * 2.0f > 0.5f;
}

// Everything is read before anything is written, by both parts.
void run_stage(Code& c, const CombinerWords::Stage& words, bool mux_high, Registers& r) {
    const Registers before = r;
    const Portion color = decode_portion(words.color_in, words.color_out), alpha = decode_portion(words.alpha_in, words.alpha_out);
    const Cond second = color.out.mux || alpha.out.mux ? second_product(before, mux_high) : truth(c, false);
    if (color.used()) {
        const Products p = multiply(color.out, {color_of(before, color.in[0]), color_of(before, color.in[1]), color_of(before, color.in[2]), color_of(before, color.in[3])}, second);
        for (uint32_t n = 1; n < 16; ++n) {
            if (!is_written(color.out, n)) continue;
            r.color[n] = written(color.out, p, n);
            if ((color.out.ab == n && color.out.blue_ab) || (color.out.cd == n && color.out.blue_cd)) r.alpha[n] = r.color[n][2];
        }
    }
    if (alpha.used()) {
        const Products p = multiply(alpha.out, {alpha_of(before, alpha.in[0]), alpha_of(before, alpha.in[1]), alpha_of(before, alpha.in[2]), alpha_of(before, alpha.in[3])}, second);
        for (uint32_t n = 1; n < 16; ++n) if (is_written(alpha.out, n)) r.alpha[n] = written(alpha.out, p, n);
    }
}

Val run_final(Code& c, const CombinerWords& words, Registers& r) {
    const FinalCombiner f = decode_final(words.final0, words.final1);
    r.set(kRegConstant0, c.row(kRowFinal));
    r.set(kRegConstant1, c.row(kRowFinal + 1));

    // Both parts of the sum lose what is below 0 before they are added. The sum goes up to 2 unless it is told to stop at 1.
    const auto part = [&](uint32_t reg, bool inverted) { return mapped(r.color[reg], inverted ? 1 : 0); };
    const Val sum = part(kRegSpecular, f.invert_specular) + part(kRegSpare0, f.invert_spare), none = c.number(0);
    r.color[kRegSum] = f.clamp_sum ? limit(sum, 0, 1) : sum;
    r.alpha[kRegSum] = none;
    r.color[kRegProduct] = color_of(r, f.in[4]) * color_of(r, f.in[5]);
    r.alpha[kRegProduct] = none;

    const Val a = color_of(r, f.in[0]), b = color_of(r, f.in[1]), blend = color_of(r, f.in[2]), rest = color_of(r, f.in[3]);
    const Val color = rest + blend * (-a + 1.0f) + b * a, alpha = alpha_of(r, f.in[6]);
    return join({color[0], color[1], color[2], alpha});
}

// The colours of the side that is seen: the vertex shader gives both.
Val vertex_color(Writer& w, const Flags& flags, uint32_t which) {
    const Val front = w.input(which, flags.flat);
    return flags.two_sided ? select(w.front_facing(), front, w.input(2 + which, flags.flat)) : front;
}

}  // namespace

Val fog_factor(Writer& w, FogCurve curve) {
    const Val fog = w.input(4), of_vertices = fog[0];
    if (curve == FogCurve::Vertex) return limit(of_vertices, 0, 1);
    // The formulas of vertex/finish.cpp, for each fragment. A distance without end has its result from there.
    const Val row = w.c.row(kRowFogCurve), distance = fog[1], at = row[0] + distance * row[1] - 1.5f;
    const Val exponent = curve == FogCurve::Exp ? at * 16.0f : curve == FogCurve::ExpAbsolute ? absolute(at) * -16.0f : at * at * -32.0f;
    return limit(select(is_nan(at) | is_infinite(at), of_vertices, power_of_two(exponent)), 0, 1);
}

Val combine(Writer& w, const Flags& flags, const std::array<Val, 4>& textures) {
    Code& c = w.c;
    const CombinerWords& words = flags.combiners;
    Registers r;
    for (uint32_t n = 0; n < 16; ++n) { r.color[n] = c.number(0, 3); r.alpha[n] = c.number(0); }
    if (reads(words, kRegFog)) {
        r.color[kRegFog] = pick(c.row(kRowFogColor), {0, 1, 2});
        r.alpha[kRegFog] = fog_factor(w, flags.fog);
    }
    if (reads(words, kRegDiffuse)) r.set(kRegDiffuse, vertex_color(w, flags, 0));
    if (reads(words, kRegSpecular)) r.set(kRegSpecular, vertex_color(w, flags, 1));
    for (uint32_t n = 0; n < 4; ++n) r.set(kRegTexture + n, textures[n]);
    r.alpha[kRegSpare0] = flags.stage[0].program == Program::None ? c.number(1) : textures[0][3];

    for (uint32_t n = 0; n < words.stages(); ++n) {
        r.set(kRegConstant0, c.row(kRowCombiner + 2 * n));
        r.set(kRegConstant1, c.row(kRowCombiner + 2 * n + 1));
        run_stage(c, words.stage[n], words.control & CombinerWords::kMuxHigh, r);
    }
    if (words.control & CombinerWords::kFinal) return limit(run_final(c, words, r), 0, 1);
    const Val spare = r.color[kRegSpare0];
    return limit(join({spare[0], spare[1], spare[2], r.alpha[kRegSpare0]}), 0, 1);
}

}  // namespace nue::legacy::xbox::gfx::frag
