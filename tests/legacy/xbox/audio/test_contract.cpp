#include "dsp/dsp.hpp"
#include "legacy/xbox/test_machine.hpp"
#include "nue_legacy/xbox/audio/apu.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;

TEST_CASE(silence) {
    xbox_test::TestMachine machine;
    audio::Sound sound(machine);
    std::vector<float> out(960, 1.0f);
    sound.pull(out);                                                            // no voice was started
    float sum = 0;
    for (const float v : out) sum += v < 0 ? -v : v;
    CHECK_EQ(sum, 0.0f);
    CHECK(!machine.line(kIrqApu) && !machine.line(kIrqAc97));
}

TEST_MAIN_BEGIN
    RUN(silence);
TEST_MAIN_END
