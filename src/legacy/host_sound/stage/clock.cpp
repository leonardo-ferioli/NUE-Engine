// No device: a thread asks a mixer that nobody hears for its sound at the right pace, so a console that follows the device goes on.
#include "stage/stage.hpp"

#include "nue/core.h"
#include "nue_legacy/host_sound/output.hpp"

#include <vector>

namespace nue::legacy::host_sound {
namespace {
constexpr uint32_t kRate = 48000, kChannels = 2, kPart = 200;                // of a second, 5 ms: about one block of the consoles

struct ClockStage final : Stage {
    ~ClockStage() override { ticker.reset(); nue_mixer_destroy(mixer); }     // first the thread
    std::vector<float> unheard;
    std::unique_ptr<Ticker> ticker;
};
}  // namespace

std::shared_ptr<Stage> open_clock() {
    auto stage = std::make_shared<ClockStage>();
    nue_mixer_desc d;
    NUE_STRUCT_INIT(&d);
    d.flags = NUE_MIXER_MANUAL;
    d.channels = kChannels;
    d.sample_rate = kRate;
    if (nue_mixer_create(&d, &stage->mixer) < 0) {
        stage->mixer = nullptr;
        NUE_LOGE("host_sound", "no mixer: %s", nue_get_last_error_message());
        return nullptr;
    }
    stage->clock = 1.0 / kPart;
    stage->unheard.resize(kRate / kPart * kChannels);
    stage->ticker = Ticker::start(1000000000 / kPart, [s = stage.get()] { nue_mixer_render(s->mixer, s->unheard.data(), kRate / kPart); });
    if (!stage->ticker) return nullptr;
    return stage;
}

}  // namespace nue::legacy::host_sound
