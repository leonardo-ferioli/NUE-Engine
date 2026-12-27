#include "ex/ex.hpp"

namespace nue::legacy::xbox::system {

void add_ex(Kernel& k) {
    Exports& e = k.bridge.exports();
    ex::add_internals(k);
    ex::add_time(k);
    ex::add_settings(e);
    ex::add_locks(e);
    ex::add_interlocked(e);
}

}  // namespace nue::legacy::xbox::system
