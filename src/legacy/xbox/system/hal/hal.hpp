// The hardware layer: what the kernel does with the board of the console on the title's behalf.
//
//   interrupts.hpp         which lines have a routine and which are masked; vectors; software interrupts
//   smbus.hpp              the two-wire bus: system controller, temperature sensor, television encoder, settings memory
//   system_controller.cpp  the chip that has the cable, the disc tray, the fan and the front lights
//   smbus_calls.cpp        the exports that reach that bus
//   pci.cpp                configuration space
//   ports.cpp              READ_PORT_BUFFER_UCHAR and its kin
//   shutdown.hpp           the ways out
//   phy.cpp                the network's cable
//   disk.cpp               what the kernel knows of the hard disk
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::hal {

void add_interrupts(Exports& e);
void add_smbus(Kernel& k);
void add_pci(Exports& e);
void add_ports(Exports& e);
void add_shutdown(Exports& e);
void add_phy(Exports& e);
void add_disk(Kernel& k);

}  // namespace nue::legacy::xbox::system::hal
