#include "xe/xe.hpp"

namespace nue::legacy::xbox::system {

void add_xe(Kernel& k) {
    xe::add_sections(k.bridge.exports());
    xe::add_identity(k);
    xe::add_launch(k);
}

}  // namespace nue::legacy::xbox::system
