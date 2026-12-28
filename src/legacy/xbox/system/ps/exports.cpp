#include "ps/process.hpp"

namespace nue::legacy::xbox::system {

void add_ps(Kernel& k) {
    ps::add_threads(k);
    ps::add_process(k.bridge.exports());
}

}  // namespace nue::legacy::xbox::system
