// The providers that ship inside libnue. The core asks for this table when its registry is created (no static initialisers: an archive member that nothing
// references would be dropped from a static libnue).
#include "internal/upscale_provider.h"

namespace nueup {
extern const nue_upscaler_ops kBilinear, kBicubic, kLanczos, kCas, kFsr1, kNis, kSgsr1;   // spatial.cpp
extern const nue_upscaler_ops kFsr2;                                               // fsr2/fsr2.cpp
extern const nue_upscaler_ops kSgsr2;                                              // sgsr2.cpp
extern const nue_upscaler_ops kAnf;                                                // anf/anf.cpp
void anf_register_pre_device_hook();                                               // anf/anf.cpp
extern const nue_upscaler_ops kArmAsr;                                             // arm_asr/arm_asr.cpp
extern const nue_upscaler_ops kFsr3;                                               // fsr_temporal.cpp
extern const nue_upscaler_ops kXess;                                               // xess/xess.cpp
extern const nue_upscaler_ops kDlss;                                               // vendor_runtime.cpp
extern const nue_upscaler_ops kMetalFxSpatial, kMetalFxTemporal;                   // metalfx/metalfx.mm (Apple), metalfx/metalfx_other.cpp
}  // namespace nueup

namespace {
const nue_upscaler_ops* const kBuiltin[] = {
    &nueup::kBilinear, &nueup::kBicubic, &nueup::kLanczos, &nueup::kCas, &nueup::kFsr1, &nueup::kNis, &nueup::kFsr2, &nueup::kFsr3, &nueup::kXess, &nueup::kDlss,
    &nueup::kSgsr1, &nueup::kSgsr2, &nueup::kArmAsr, &nueup::kAnf, &nueup::kMetalFxSpatial, &nueup::kMetalFxTemporal,
};
}  // namespace

extern "C" const nue_upscaler_ops* const* nue_upscale_builtin_providers(uint32_t* out_count) {
    // providers that must act before a device exists register their gfx pre-device hooks here, once (the core builds its registry before any gfx context)
    static const bool hooks = [] {
        nueup::anf_register_pre_device_hook();
        return true;
    }();
    (void)hooks;
    *out_count = uint32_t(sizeof(kBuiltin) / sizeof(kBuiltin[0]));
    return kBuiltin;
}
