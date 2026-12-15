// The providers that ship inside libnue. The core asks for this table when its registry is created (no static initialisers: an archive member that nothing
// references would be dropped from a static libnue).
#include "internal/upscale_provider.h"

namespace nueup {
extern const nue_upscaler_ops kBilinear;
}

namespace {
const nue_upscaler_ops* const kBuiltin[] = {
    &nueup::kBilinear,
};
}

extern "C" const nue_upscaler_ops* const* nue_upscale_builtin_providers(uint32_t* out_count) {
    *out_count = uint32_t(sizeof(kBuiltin) / sizeof(kBuiltin[0]));
    return kBuiltin;
}
