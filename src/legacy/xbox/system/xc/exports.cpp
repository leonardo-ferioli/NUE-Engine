#include "xc/xc.hpp"

namespace nue::legacy::xbox::system {

void add_xc(Kernel& k) {
    using namespace xc;
    add_hashes(k);
    add_ciphers(k);
    add_public_keys(k);
    add_vector(k);
}

}  // namespace nue::legacy::xbox::system
