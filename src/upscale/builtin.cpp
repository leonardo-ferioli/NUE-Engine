// The providers that ship inside libnue. The core asks for this table when its registry is created (no static initialisers: an archive member that nothing
// references would be dropped from a static libnue).
#include "internal/upscale_provider.h"

namespace nueup {
extern const nue_upscaler_ops kBilinear, kBicubic, kLanczos, kCas, kFsr1, kNis, kSgsr1;   // spatial.cpp
extern const nue_upscaler_ops kFsr2;                                               // fsr2/fsr2.cpp
extern const nue_upscaler_ops kSgsr2;                                              // sgsr2.cpp
extern const nue_upscaler_ops kArmAsr;                                             // arm_asr/arm_asr.cpp
extern const nue_upscaler_ops kFsr3;                                               // fsr_temporal.cpp
extern const nue_upscaler_ops kXess, kDlss;                                        // vendor_runtime.cpp
}  // namespace nueup

namespace {
const nue_upscaler_ops* const kBuiltin[] = {
    &nueup::kBilinear, &nueup::kBicubic, &nueup::kLanczos, &nueup::kCas, &nueup::kFsr1, &nueup::kNis, &nueup::kFsr2, &nueup::kFsr3, &nueup::kXess, &nueup::kDlss,
    &nueup::kSgsr1, &nueup::kSgsr2, &nueup::kArmAsr,
};
}  // namespace

extern "C" const nue_upscaler_ops* const* nue_upscale_builtin_providers(uint32_t* out_count) {
    *out_count = uint32_t(sizeof(kBuiltin) / sizeof(kBuiltin[0]));
    return kBuiltin;
}
