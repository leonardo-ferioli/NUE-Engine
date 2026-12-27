// Nothing yet: the package n3ds-modules-net puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "ipc/service.hpp"

namespace nue::legacy::n3ds::kernel {
void add_network_services(KernelServices&, ServiceManager&) {}
}  // namespace nue::legacy::n3ds::kernel
