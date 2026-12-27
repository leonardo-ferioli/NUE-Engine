// Nothing yet: the package n3ds-modules-net puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "ipc/service.hpp"

namespace nue::legacy::n3ds::kernel {
void add_module_services(KernelServices&, ServiceManager&, const std::vector<const arm::A32Module*>&) {}
}  // namespace nue::legacy::n3ds::kernel
