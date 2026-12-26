#include "kernel.hpp"

namespace nue::legacy::xbox::system {

struct Dispatcher::Impl {};                                         // package xbox-ke writes the class
Dispatcher::Dispatcher(Kernel& kernel) : kernel_(kernel), impl_(std::make_unique<Impl>()) {}
Dispatcher::~Dispatcher() = default;

uint64_t Dispatcher::deadline(const int64_t* timeout) const {
    if (!timeout) return kForever;
    const uint64_t now = kernel_.bridge.clock().now();
    if (*timeout <= 0) return now + uint64_t(-*timeout) * 100;
    const uint64_t system = kernel_.system_time();
    return uint64_t(*timeout) <= system ? now : now + (uint64_t(*timeout) - system) * 100;
}

}  // namespace nue::legacy::xbox::system
