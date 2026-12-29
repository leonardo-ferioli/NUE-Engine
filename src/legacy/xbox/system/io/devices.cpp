// Device objects. The kernel has them for the disc and the partitions; a driver that comes with a title makes its own. A device answers requests with the routines of its driver.
#include "io/devices.hpp"

#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::io {

uint32_t create_device(Kernel& k, const NewDevice& d) {
    const uint32_t bytes = uint32_t(sizeof(DeviceObject)) + d.extension_bytes, body = k.objects.create(ObjectType::Device, bytes);
    if (!body) return 0;
    const uint32_t queue = body + uint32_t(offsetof(DeviceObject, DeviceQueue)), list = queue + uint32_t(offsetof(DeviceQueue, List));
    // One that has a file system on it is not its own volume: nothing is mounted yet.
    const bool mountable = d.type == kDeviceDisk || d.type == kDeviceCdRom || d.type == kDeviceMemoryUnit || d.type == kDeviceMediaBoard;
    DeviceObject& o = *k.ptr<DeviceObject>(body);
    o.Type = kIoDevice;
    o.Size = uint16_t(bytes);
    o.DriverObject = d.driver;
    o.MountedOrSelfDevice = mountable ? 0 : body;
    o.Flags = d.flags;
    o.DeviceExtension = d.extension_bytes ? body + uint32_t(sizeof(DeviceObject)) : 0;      // right behind it
    o.DeviceType = d.type;
    o.StackSize = 1;
    o.SectorSize = d.sector;
    o.DeviceQueue = {ke::kDeviceQueueObject, uint8_t(sizeof(DeviceQueue)), 0, {list, list}};
    ke::fill_header(k, body + uint32_t(offsetof(DeviceObject, DeviceLock)), kSynchronizationEvent, sizeof(KEvent), 1);
    return body;
}
void device_opened(Kernel& k, uint32_t device) { ++k.ptr<DeviceObject>(device)->ReferenceCount; }
void device_closed(Kernel& k, uint32_t device) {
    DeviceObject& d = *k.ptr<DeviceObject>(device);
    if (--d.ReferenceCount == 0 && d.DeletePending) k.objects.dereference(device);
}

namespace {
NtStatus IoCreateDevice(X86Context& ctx, uint32_t driver, uint32_t extension_bytes, Guest<AnsiString> name, uint32_t type, uint8_t exclusive, Guest<uint32_t> device) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t flags = kInitializing | (name ? kHasName : 0u) | (exclusive ? kExclusive : 0u);
    uint32_t body = create_device(k, {.driver = driver, .type = uint8_t(type), .flags = flags, .extension_bytes = extension_bytes}), handle = 0;
    if (!body) return kStatusInsufficientResources;
    const ObjectAttributes attributes{0, name.address, kObjectPermanent};
    const NtStatus status = k.objects.insert(body, name ? &attributes : nullptr, handle, 1);
    if (status < 0) return status;
    k.objects.close(handle);                                        // drivers have the pointer
    *k.ptr(device) = body;
    return status;
}
void IoDeleteDevice(X86Context& ctx, uint32_t device) {
    Kernel& k = Kernel::of(ctx);
    DeviceObject& d = *k.ptr<DeviceObject>(device);
    if (d.Flags & kHasName) k.objects.make_temporary(device);
    d.DeletePending = 1;
    if (d.ReferenceCount) return;                                   // the last file on it takes it along
    const uint32_t routine = d.DriverObject ? k.ptr<DriverObject>(d.DriverObject)->DeleteDevice : 0;
    if (routine) x86::call_guest(ctx, routine, {device});           // which gives the reference back itself
    else k.objects.dereference(device);
}
}  // namespace

void add_devices(Exports& e) {
    NUE_XBOX_EXPORT(e, IoCreateDevice);
    NUE_XBOX_EXPORT(e, IoDeleteDevice);
}

}  // namespace nue::legacy::xbox::system::io
