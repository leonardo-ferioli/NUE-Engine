// Nothing yet: the package n3ds-files puts its own code in this file's place. It is here so that what calls it links meanwhile.
#include "ipc/service.hpp"

namespace nue::legacy::n3ds {
std::unique_ptr<Storage> create_vfs_storage(const std::string&) { return nullptr; }
std::unique_ptr<Storage> create_memory_storage() { return nullptr; }

namespace kernel {
void add_file_services(KernelServices&, ServiceManager&) {}
}  // namespace kernel
}  // namespace nue::legacy::n3ds
