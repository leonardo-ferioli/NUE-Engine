// The kernel's memory functions. What a page is and how many there are is Memory's (bridge/memory.hpp); here are the rules by which a title gets them.
//
//   virtual_memory*.cpp   the user region (class VirtualMemory)
//   virtual_calls.cpp     NtAllocateVirtualMemory, NtFreeVirtualMemory, NtProtectVirtualMemory, NtQueryVirtualMemory
//   protection.cpp        which PAGE_* values are accepted, and what they are read back as
//   contiguous.cpp        RAM in one piece, for chips
//   system_memory.cpp     pages and stacks at 0xD0000000
//   physical.cpp          physical addresses, locked pages, addresses of devices, protections
//   pool.cpp              ExAllocatePool and its kin
//   statistics.cpp        MmQueryStatistics
//   debug_kit.cpp         the five functions of development kits
//   kernel_image.cpp      what can be read at 0x80010000
#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::mm {

// ---- protection.cpp. What the processor makes of a protection, again as a PAGE_* value; 0: the kernel does not accept it.
uint32_t user_protection(uint32_t given);                           // the user region
uint32_t system_protection(uint32_t given);                         // RAM in one piece and the system region: read only or read-write, and how it is cached

void add_virtual_memory(Exports& e);
void add_contiguous(Exports& e);
void add_system_memory(Exports& e);
void add_physical(Exports& e);
void add_pool(Exports& e);
void add_statistics(Exports& e);
void add_debug_kit(Exports& e);
void add_kernel_image(Kernel& k);

}  // namespace nue::legacy::xbox::system::mm
