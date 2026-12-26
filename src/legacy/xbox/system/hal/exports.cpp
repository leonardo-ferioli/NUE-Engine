#include "kernel.hpp"

namespace nue::legacy::xbox::system {
namespace {
void HalReturnToFirmware(X86Context& ctx, uint32_t reason) {
    Kernel& k = Kernel::of(ctx);
    if (k.config.on_exit) k.config.on_exit(reason, {});
    k.processor().end_run(0);
}
}  // namespace

void add_hal(Kernel& k) {                                           // package xbox-core
    NUE_XBOX_EXPORT(k.bridge.exports(), HalReturnToFirmware);
}

}  // namespace nue::legacy::xbox::system
