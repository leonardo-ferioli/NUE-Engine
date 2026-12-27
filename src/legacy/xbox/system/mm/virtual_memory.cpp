// Package xbox-mm writes this class.
#include "kernel.hpp"

namespace nue::legacy::xbox::system {

NtStatus VirtualMemory::allocate(uint32_t&, uint32_t, uint32_t&, uint32_t, uint32_t) { return kStatusNotImplemented; }
NtStatus VirtualMemory::free(uint32_t&, uint32_t&, uint32_t) { return kStatusNotImplemented; }
NtStatus VirtualMemory::protect(uint32_t&, uint32_t&, uint32_t, uint32_t&) { return kStatusNotImplemented; }
NtStatus VirtualMemory::query(uint32_t, MemoryInformation&) { return kStatusNotImplemented; }

}  // namespace nue::legacy::xbox::system
