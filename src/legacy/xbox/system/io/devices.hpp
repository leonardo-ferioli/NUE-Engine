// Device objects, and the driver behind those that the kernel has itself.
#pragma once
#include "io/volume.hpp"

namespace nue::legacy::xbox::system::io {

struct NewDevice { uint32_t driver = 0; uint8_t type = 0; uint32_t sector = 0, flags = 0, extension_bytes = 0; };
uint32_t create_device(Kernel& k, const NewDevice& d);              // its body, with the caller's reference; 0: no memory
uint32_t disk_driver(Kernel& k);                                    // a DRIVER_OBJECT whose routines are ours: driver.cpp
void device_opened(Kernel& k, uint32_t device);                     // somebody uses it: ReferenceCount
void device_closed(Kernel& k, uint32_t device);                     // nobody any more, and IoDeleteDevice was called: it goes

void add_devices(Exports& e);
void add_irps(Exports& e);
void add_irp_building(Exports& e);
void add_packets(Exports& e);

}  // namespace nue::legacy::xbox::system::io
