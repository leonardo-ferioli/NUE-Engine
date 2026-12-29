// Random words of the register combiners: the shader against combiners that were written elsewhere, from another reading of the same chip.
//
// Left out are the four places where that program does what a console was not seen to do; test_fragment_combiners.cpp has the readings. It lets the sum win a register
// that several results name, lets a negative part lower the sum of the final combiner, cuts spare 0's alpha to a byte where the chip rounds it, and takes two scales
// that are not defined for none.
#include "fragment_eval.hpp"

extern "C" {
#include "nv2a_combiner.h"
}

using namespace xbox_test;

namespace {

Nv2aCombiner words_of(const gfx::KelvinState& s) {
    Nv2aCombiner w{};
    for (uint32_t n = 0; n < 8; ++n) {
        w.color_icw[n] = s.get(gfx::kCombinerColorIn + 4 * n);
        w.alpha_icw[n] = s.get(gfx::kCombinerAlphaIn + 4 * n);
        w.color_ocw[n] = s.get(gfx::kCombinerColorOut + 4 * n);
        w.alpha_ocw[n] = s.get(gfx::kCombinerAlphaOut + 4 * n);
        w.factor0[n] = s.get(gfx::kCombinerConstant0 + 4 * n);
        w.factor1[n] = s.get(gfx::kCombinerConstant1 + 4 * n);
    }
    w.final0 = s.get(gfx::kFinalCombiner0);
    w.final1 = s.get(gfx::kFinalCombiner1);
    w.final_c0 = s.get(gfx::kFinalConstant0);
    w.final_c1 = s.get(gfx::kFinalConstant1);
    w.control = s.get(gfx::kCombinerControl);
    w.stage_program = s.get(gfx::kStagePrograms);
    return w;
}

}  // namespace

TEST_CASE(random_words) {
    Random random(19991031);
    uint32_t compared = 0;
    for (uint32_t round = 0; round < 4000; ++round) {
        RandomCombiners made(random, 1 + round % 8, true);
        const CombinerTrace trace = CombinerChip(made.scene.s, made.in).run();
        if (trace.close_call || trace.truncation_matters || trace.negative_part || trace.shared_register) continue;
        const Nv2aCombiner words = words_of(made.scene.s);
        float texture[4][4], expected[4];
        for (unsigned n = 0; n < 4; ++n) for (unsigned c = 0; c < 4; ++c) texture[n][c] = made.in.texture[n][c];
        nv2a_rc_eval(&words, made.in.diffuse.data(), made.in.specular.data(), made.in.fog.data(), texture, expected);
        const Fragment f = made.scene.run();
        ++compared;
        for (unsigned c = 0; c < 4; ++c) {
            CHECK_NEAR(f.color[c], expected[c], 1e-3);
            if (std::fabs(f.color[c] - expected[c]) > 1e-3) { std::printf("  round %u, component %u\n", round, c); return; }
        }
    }
    std::printf("  %u states compared\n", compared);
    CHECK(compared > 800);
}

TEST_MAIN_BEGIN
    RUN(random_words);
TEST_MAIN_END
