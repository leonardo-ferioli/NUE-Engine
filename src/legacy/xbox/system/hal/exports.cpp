#include "hal/hal.hpp"

namespace nue::legacy::xbox::system {

void add_hal(Kernel& k) {
    Exports& e = k.bridge.exports();
    hal::add_interrupts(e);
    hal::add_smbus(k);
    hal::add_pci(e);
    hal::add_ports(e);
    hal::add_shutdown(e);
    hal::add_phy(e);
    hal::add_disk(k);
}

}  // namespace nue::legacy::xbox::system
