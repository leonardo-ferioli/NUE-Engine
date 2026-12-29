#include "ob/ob.hpp"

namespace nue::legacy::xbox::system {

void add_ob(Kernel& k) {
    ob::add_directories(k);                                         // first: whoever comes later may give names
    ob::add_references(k.bridge.exports());
    ob::add_creation(k.bridge.exports());
    ob::add_links(k.bridge.exports());
}

}  // namespace nue::legacy::xbox::system
