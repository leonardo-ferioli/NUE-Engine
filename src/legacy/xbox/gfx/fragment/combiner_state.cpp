#include "fragment/combiner_state.hpp"

#include <algorithm>

namespace nue::legacy::xbox::gfx::frag {
namespace {

// Bits of an output word. Registers: C * D in bits 0 to 3, A * B in 4 to 7, the sum in 8 to 11.
constexpr uint32_t kDotCD = 1u << 12, kDotAB = 1u << 13, kMux = 1u << 14, kBias = 1u << 15, kBlueCD = 1u << 18, kBlueAB = 1u << 19;
constexpr uint32_t kColorBits = 0xFFFFF, kAlphaBits = 0x3CFFF;      // the part for alpha has neither dot products nor blue
// Bits 0 to 7 of the final combiner's second word.
constexpr uint32_t kClampSum = 0x80, kInvertSpecular = 0x40, kInvertSpare = 0x20;

constexpr uint32_t byte_of(uint32_t word, unsigned n) { return word >> (24 - 8 * n) & 0xFF; }  // the first operand is the highest byte
constexpr uint32_t register_of(uint32_t operand) { return operand & 15; }

// Without what is not used: two states that draw the same make one shader.
void put_portion(uint32_t in, uint32_t out, uint32_t& to_in, uint32_t& to_out) {
    for (const unsigned at : {0u, 4u, 8u}) if (!is_writable(out >> at & 15)) out &= ~(15u << at);
    const uint32_t cd = out & 15, ab = out >> 4 & 15, sum = out >> 8 & 15;
    if (!(ab | cd | sum)) return;
    if (!ab) out &= ~kBlueAB;
    if (!cd) out &= ~kBlueCD;
    if (!sum) out &= ~kMux;
    if (!(ab | sum)) { in &= 0x0000FFFF; out &= ~kDotAB; }
    if (!(cd | sum)) { in &= 0xFFFF0000; out &= ~kDotCD; }
    to_in = in;
    to_out = out;
}

void put_final(uint32_t w0, uint32_t w1, CombinerWords& to) {
    if (!(w0 | w1)) return;
    to.control |= CombinerWords::kFinal;
    bool product = register_of(byte_of(w1, 2)) == kRegProduct;
    for (unsigned n = 0; n < 4; ++n) product = product || register_of(byte_of(w0, n)) == kRegProduct;
    if (!product) w1 &= 0x0000FFFF;
    bool sum = false;
    for (unsigned n = 0; n < 4; ++n) sum = sum || register_of(byte_of(w0, n)) == kRegSum;
    for (unsigned n = 0; n < 3; ++n) sum = sum || register_of(byte_of(w1, n)) == kRegSum;
    w1 &= sum ? ~0x1Fu : ~0xFFu;
    to.final0 = w0;
    to.final1 = w1;
}

Operand operand(uint32_t byte) { return {uint8_t(byte & 15), (byte & 16) != 0, uint8_t(byte >> 5 & 7)}; }

template <class Test> bool any_operand(const CombinerWords& w, Test&& test) {
    for (uint32_t n = 0; n < w.stages(); ++n) for (unsigned i = 0; i < 4; ++i) if (test(byte_of(w.stage[n].color_in, i)) || test(byte_of(w.stage[n].alpha_in, i))) return true;
    if (!(w.control & CombinerWords::kFinal)) return false;
    for (unsigned i = 0; i < 4; ++i) if (test(byte_of(w.final0, i))) return true;
    return test(byte_of(w.final1, 0)) || test(byte_of(w.final1, 1)) || test(byte_of(w.final1, 2));
}

}  // namespace

CombinerWords combiner_words(const KelvinState& s) {
    CombinerWords w;
    const uint32_t count = std::min(s.bits(kCombinerControl, 0, 8), 8u);
    uint32_t used = 0;
    bool mux = false;
    for (uint32_t n = 0; n < count; ++n) {
        CombinerWords::Stage& stage = w.stage[n];
        put_portion(s.get(kCombinerColorIn + 4 * n), s.get(kCombinerColorOut + 4 * n) & kColorBits, stage.color_in, stage.color_out);
        put_portion(s.get(kCombinerAlphaIn + 4 * n), s.get(kCombinerAlphaOut + 4 * n) & kAlphaBits, stage.alpha_in, stage.alpha_out);
        const uint32_t out = stage.color_out | stage.alpha_out;
        if (out) used = n + 1;
        mux = mux || (out & kMux);
    }
    w.control = used;
    if (mux && s.bits(kCombinerControl, 8, 1)) w.control |= CombinerWords::kMuxHigh;
    put_final(s.get(kFinalCombiner0), s.get(kFinalCombiner1), w);
    return w;
}

void append(const CombinerWords& w, Key& key) {
    key.push_back(w.control);
    if (w.control & CombinerWords::kFinal) key.insert(key.end(), {w.final0, w.final1});
    for (uint32_t n = 0; n < w.stages(); ++n) key.insert(key.end(), {w.stage[n].color_in, w.stage[n].alpha_in, w.stage[n].color_out, w.stage[n].alpha_out});
}

CombinerWords read_combiner_words(const Key& key, size_t at) {
    const auto next = [&] { return at < key.size() ? key[at++] : 0u; };
    CombinerWords w;
    w.control = next();
    if (w.stages() > w.stage.size()) w.control = 0;
    if (w.control & CombinerWords::kFinal) { w.final0 = next(); w.final1 = next(); }
    for (uint32_t n = 0; n < w.stages(); ++n) { w.stage[n].color_in = next(); w.stage[n].alpha_in = next(); w.stage[n].color_out = next() & kColorBits; w.stage[n].alpha_out = next() & kAlphaBits; }
    return w;
}

bool reads(const CombinerWords& w, uint32_t reg) {
    const bool in_sum = reg == kRegSpecular || reg == kRegSpare0;
    return any_operand(w, [&](uint32_t byte) { return register_of(byte) == reg || (in_sum && register_of(byte) == kRegSum); });
}
bool reads_alpha(const CombinerWords& w, uint32_t reg) {
    return any_operand(w, [&](uint32_t byte) { return register_of(byte) == reg && (byte & 16); });
}

Portion decode_portion(uint32_t in, uint32_t out) {
    static constexpr float kScales[4] = {1, 2, 4, 0.5f};
    Portion p;
    for (unsigned n = 0; n < 4; ++n) p.in[n] = operand(byte_of(in, n));
    p.out.cd = uint8_t(out & 15);
    p.out.ab = uint8_t(out >> 4 & 15);
    p.out.sum = uint8_t(out >> 8 & 15);
    p.out.dot_cd = out & kDotCD;
    p.out.dot_ab = out & kDotAB;
    p.out.mux = out & kMux;
    p.out.blue_cd = out & kBlueCD;
    p.out.blue_ab = out & kBlueAB;
    p.out.bias = out & kBias ? -0.5f : 0.0f;
    p.out.scale = kScales[out >> 16 & 3];
    return p;
}

FinalCombiner decode_final(uint32_t w0, uint32_t w1) {
    FinalCombiner f;
    for (unsigned n = 0; n < 4; ++n) f.in[n] = operand(byte_of(w0, n));
    for (unsigned n = 0; n < 3; ++n) f.in[4 + n] = operand(byte_of(w1, n));
    f.clamp_sum = w1 & kClampSum;
    f.invert_specular = w1 & kInvertSpecular;
    f.invert_spare = w1 & kInvertSpare;
    return f;
}

}  // namespace nue::legacy::xbox::gfx::frag
