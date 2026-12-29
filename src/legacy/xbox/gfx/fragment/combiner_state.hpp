// The register combiners: up to eight stages that multiply and add colours, in one part for red, green and blue and one for alpha, and a last stage of another kind.
// The chip's words, without what cannot change the result, are the part of a key; decoded, they are what combiners.cpp writes a shader from.
#pragma once
#include "interface.hpp"

namespace nue::legacy::xbox::gfx::frag {

// Of an operand or a result. A result that goes to a register which cannot be written is dropped.
enum Register : uint8_t {
    kRegZero = 0, kRegConstant0 = 1, kRegConstant1 = 2, kRegFog = 3, kRegDiffuse = 4, kRegSpecular = 5, kRegTexture = 8 /* [4] */, kRegSpare0 = 12, kRegSpare1 = 13,
    kRegSum = 14, kRegProduct = 15,                                 // the final combiner's: specular + spare 0, and E * F
};
constexpr bool is_writable(uint32_t reg) { return reg == kRegDiffuse || reg == kRegSpecular || (reg >= kRegTexture && reg <= kRegSpare1); }

struct CombinerWords {
    static constexpr uint32_t kMuxHigh = 1u << 8, kFinal = 1u << 9;
    struct Stage { uint32_t color_in = 0, alpha_in = 0, color_out = 0, alpha_out = 0; };

    uint32_t control = 0;                                           // stages, kMuxHigh, kFinal: the final combiner has words
    std::array<Stage, 8> stage{};
    uint32_t final0 = 0, final1 = 0;

    uint32_t stages() const { return control & 15; }
};
CombinerWords combiner_words(const KelvinState& state);
void append(const CombinerWords& words, Key& key);
CombinerWords read_combiner_words(const Key& key, size_t at);

// Whether an operand is this register, or this register's alpha. The parts of the sum of the final combiner count.
bool reads(const CombinerWords& words, uint32_t reg);
bool reads_alpha(const CombinerWords& words, uint32_t reg);

// ---- decoded
struct Operand {
    uint8_t from = kRegZero;
    bool alpha = false;                                             // in the part for colours: alpha three times. In the part for alpha: alpha, and otherwise blue
    uint8_t mapping = 0;
};
struct Results {
    uint8_t ab = 0, cd = 0, sum = 0;                                // where A * B, C * D and their sum go
    bool dot_ab = false, dot_cd = false;                            // the sum of the three products instead
    bool mux = false;                                               // A * B or C * D by a bit of spare 0's alpha, instead of the sum
    bool blue_ab = false, blue_cd = false;                          // blue goes to the register's alpha too
    float bias = 0, scale = 1;                                      // (x + bias) * scale
};
struct Portion {
    std::array<Operand, 4> in;
    Results out;
    bool used() const { return (out.ab | out.cd | out.sum) != 0; }
};
struct FinalCombiner {
    std::array<Operand, 7> in;                                      // A to G
    bool clamp_sum = false, invert_specular = false, invert_spare = false;
};
Portion decode_portion(uint32_t in, uint32_t out);
FinalCombiner decode_final(uint32_t final0, uint32_t final1);

}  // namespace nue::legacy::xbox::gfx::frag
