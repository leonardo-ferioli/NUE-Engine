// Formats of an output port, and the layer without a device: it starts and stops.
#include "nue_test.h"
#include "support/guest.hpp"
#include "module.hpp"
#include "out/port.hpp"

using namespace nue::legacy::ps4;

TEST_CASE(formats) {
    audio::PortFormat f;
    CHECK(audio::read_format(1, f) && f.channels == 2 && f.frame_bytes() == 4);
    CHECK(audio::read_format(5 | 1 << 16, f) && f.channels == 8 && f.frame_bytes() == 32 && !f.standard_order);      // the upper bits are attributes
    CHECK(audio::read_format(6, f) && f.sample == audio::Sample::S16 && f.standard_order);
    CHECK(!audio::read_format(8, f));
    CHECK(audio::valid_grain(256) && audio::valid_grain(2048) && !audio::valid_grain(0) && !audio::valid_grain(300) && !audio::valid_grain(2304));
}
TEST_CASE(silent) {
    AudioConfig config;
    config.silent = true;
    add_audio(config);
    CHECK(audio::mixer() == nullptr && audio::configuration().silent);
    stop_audio();
}

TEST_MAIN_BEGIN
    RUN(formats);
    RUN(silent);
TEST_MAIN_END
