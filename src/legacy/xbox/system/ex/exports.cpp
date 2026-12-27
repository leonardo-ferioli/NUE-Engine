#include "kernel.hpp"

namespace nue::legacy::xbox::system {

void add_ex(Kernel& k) {                                            // package xbox-core
    k.add_variable(156, 4);                                         // KeTickCount
}

}  // namespace nue::legacy::xbox::system
