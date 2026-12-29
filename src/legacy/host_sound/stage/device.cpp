// A mixer that the machine's device asks for sound: nue_audio knows the sound system and follows its default device.
#include "stage/stage.hpp"

#include "nue/core.h"

namespace nue::legacy::host_sound {
namespace {
struct DeviceStage final : Stage {
    ~DeviceStage() override { nue_mixer_destroy(mixer); }
};
}  // namespace

uint32_t device_channels() {
    nue_audio_device_info info;
    NUE_STRUCT_INIT(&info);
    if (nue_audio_get_device_info(0, &info) < 0) return 2;
    return info.preferred.channels >= 8 ? 8 : info.preferred.channels >= 6 ? 6 : 2;
}

std::shared_ptr<Stage> open_device() {
    auto stage = std::make_shared<DeviceStage>();
    nue_mixer_desc d;
    NUE_STRUCT_INIT(&d);
    d.channels = device_channels();                         // and the device's own rate: what is resampled here once is not resampled again
    if (nue_mixer_create(&d, &stage->mixer) >= 0) return stage;
    stage->mixer = nullptr;
    NUE_LOGW("host_sound", "no sound: %s. A clock takes the place of the device", nue_get_last_error_message());
    return nullptr;
}

}  // namespace nue::legacy::host_sound
