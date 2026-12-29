// Requests as drivers have them: an IRP, a record in the title's memory with one stack location for each driver it goes through. Titles rarely make them. Who does brings a driver of its
// own (a debugger's transport, a memory unit's file system) or talks to the disk directly.
//
//   irps.cpp          the record itself, and handing it to a driver
//   irp_complete.cpp  its end: the routines of the drivers above, then whoever asked for it
//   irp_build.cpp     requests for a device, filled in
//   packets.cpp       one request after the other for a driver that has a StartIo routine
//   devices.cpp       device objects
//   driver.cpp        the driver of our own devices
#pragma once
#include "io/devices.hpp"

namespace nue::legacy::xbox::system::io {

inline constexpr uint32_t kIrpTail = uint32_t(offsetof(Irp, Tail));          // where the queue entry and the APC of a request lie in it

void fill_irp(Kernel& k, uint32_t irp, uint32_t bytes, int8_t locations);
uint32_t allocate_irp(Kernel& k, int8_t locations);                          // 0: no memory
void queue_irp(Kernel& k, uint32_t irp);                                     // among those of its thread
void unqueue_irp(Kernel& k, uint32_t irp);
inline StackLocation& location(Kernel& k, uint32_t irp) { return *k.ptr<StackLocation>(k.ptr<Irp>(irp)->CurrentStackLocation); }        // of the driver that has it
inline StackLocation& next_location(Kernel& k, uint32_t irp) { return *k.ptr<StackLocation>(k.ptr<Irp>(irp)->CurrentStackLocation - uint32_t(sizeof(StackLocation))); }

NtStatus call_driver(X86Context& ctx, uint32_t device, uint32_t irp);
void complete_irp(X86Context& ctx, uint32_t irp, int8_t boost);
// A driver's answer that is there at once.
NtStatus complete(X86Context& ctx, uint32_t irp, NtStatus status, uint32_t information = 0);

struct IrpRoutines { uint32_t finish = 0, drop = 0, freed = 0; };           // guest addresses of ours: irp_complete.cpp
void add_irp_completion(Kernel& k);

}  // namespace nue::legacy::xbox::system::io
