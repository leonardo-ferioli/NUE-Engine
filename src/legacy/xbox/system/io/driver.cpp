// The driver of the disc and of the disk, for whoever finds one of their device objects and sends it requests: it reads and writes sectors and answers control codes. Files do not go
// through it. They come from the host, in read_write.cpp.
#include "io/files.hpp"
#include "io/irps.hpp"
#include "io/requests.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
struct DiskDriver { uint32_t object = 0; };

NtStatus DiskSectors(X86Context& ctx, uint32_t device, uint32_t irp) {
    Kernel& k = Kernel::of(ctx);
    Volume* const v = k.state<Drives>().of_device(device);
    if (!v) return complete(ctx, irp, kStatusNoSuchDevice);
    const StackLocation l = location(k, irp);
    const uint32_t bytes = l.Parameters[0], buffer = k.ptr<Irp>(irp)->UserBuffer;
    const uint64_t offset = uint64_t(l.Parameters[3]) << 32 | l.Parameters[2];
    if (offset % v->sector || bytes % v->sector) return complete(ctx, irp, kStatusInvalidParameter);
    if (!there(k, {{buffer, bytes}})) return complete(ctx, irp, kStatusAccessViolation);
    NtStatus status = kStatusSuccess;
    if (bytes) status = l.MajorFunction == kMajorWrite ? write_raw(k, *v, offset, k.ptr<uint8_t>(buffer), bytes) : read_raw(k, *v, offset, k.ptr<uint8_t>(buffer), bytes);
    return complete(ctx, irp, status, status == kStatusSuccess ? bytes : 0);
}
NtStatus DiskControl(X86Context& ctx, uint32_t device, uint32_t irp) {
    Kernel& k = Kernel::of(ctx);
    Volume* const v = k.state<Drives>().of_device(device);
    if (!v) return complete(ctx, irp, kStatusNoSuchDevice);
    const StackLocation l = location(k, irp);
    uint32_t information = 0;
    const NtStatus status = device_control(k, *v, {l.Parameters[3], l.Parameters[1], l.Parameters[2], k.ptr<Irp>(irp)->UserBuffer, l.Parameters[0]}, information);
    return complete(ctx, irp, status, information);
}
NtStatus DiskNothing(X86Context& ctx, uint32_t, uint32_t irp) { return complete(ctx, irp, kStatusSuccess); }       // flush, shutdown: the host has everything already
NtStatus DiskInvalid(X86Context& ctx, uint32_t, uint32_t irp) { return complete(ctx, irp, kStatusInvalidDeviceRequest); }
}  // namespace

uint32_t disk_driver(Kernel& k) {
    uint32_t& object = k.state<DiskDriver>().object;
    if (object) return object;
    object = k.allocate(sizeof(DriverObject));
    Exports& e = k.bridge.exports();
    DriverObject& d = *k.ptr<DriverObject>(object);
    const uint32_t invalid = e.callback(&x86::host_function<&DiskInvalid>, "the disk's driver: not a request for it");
    for (uint32_t& routine : d.MajorFunction) routine = invalid;
    d.MajorFunction[kMajorRead] = d.MajorFunction[kMajorWrite] = e.callback(&x86::host_function<&DiskSectors>, "the disk's driver: sectors");
    d.MajorFunction[kMajorDeviceControl] = e.callback(&x86::host_function<&DiskControl>, "the disk's driver: control codes");
    d.MajorFunction[kMajorFlush] = d.MajorFunction[kMajorShutdown] = e.callback(&x86::host_function<&DiskNothing>, "the disk's driver: nothing to do");
    return object;
}

}  // namespace nue::legacy::xbox::system::io
