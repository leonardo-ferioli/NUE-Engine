// The 113 reverb environments of the EFX / EAX model (EAX 1.0 and 2.0 environments, I3DL2 and game presets) as nue_reverb_params.
// The numbers (efx_presets.inc) come from OpenAL Soft's include/AL/efx-presets.h, see docs/THIRD_PARTY_AUDIO.md (licence flagged there).
#include "nue/audio_dsp.h"

#include <cctype>
#include <string>

namespace {

struct Preset {
    const char* name;
    nue_reverb_params v;
};

const Preset kPresets[] = {
#include "efx_presets.inc"
};
constexpr uint32_t kCount = uint32_t(sizeof(kPresets) / sizeof(kPresets[0]));
static_assert(kCount == NUE_EFX_PRESET_COUNT, "preset table and NUE_EFX_PRESET_COUNT disagree");

std::string key(const char* s) {
    std::string k;
    for (; *s; ++s) if (*s != ' ' && *s != '_' && *s != '-') k.push_back(char(std::tolower(static_cast<unsigned char>(*s))));
    return k;
}

} // namespace

NUE_API const char* NUE_CALL nue_efx_preset_name(uint32_t index) { return index < kCount ? kPresets[index].name : nullptr; }

NUE_API nue_result NUE_CALL nue_efx_preset(uint32_t index, nue_reverb_params* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    if (index >= kCount) return NUE_ERR_NOT_FOUND;
    *out = kPresets[index].v;
    return NUE_OK;
}

NUE_API nue_result NUE_CALL nue_efx_preset_by_name(const char* name, nue_reverb_params* out) {
    if (!name || !out) return NUE_ERR_INVALID_ARGUMENT;
    const std::string k = key(name);
    for (const Preset& p : kPresets) if (key(p.name) == k) { *out = p.v; return NUE_OK; }
    return NUE_ERR_NOT_FOUND;
}
