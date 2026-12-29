#include "io/irps.hpp"

#include "ex/lists.hpp"

#include <cstring>

namespace nue::legacy::xbox::system::io {

void fill_irp(Kernel& k, uint32_t irp, uint32_t bytes, int8_t locations) {
    std::memset(k.ptr<uint8_t>(irp), 0, bytes);
    Irp& i = *k.ptr<Irp>(irp);
    i.Type = kIoIrp;
    i.Size = uint16_t(bytes);
    i.StackCount = locations;
    i.CurrentLocation = int8_t(locations + 1);                      // before the first driver
    i.CurrentStackLocation = irp + uint32_t(sizeof(Irp)) + uint32_t(locations) * uint32_t(sizeof(StackLocation));
    make_empty(k, irp + uint32_t(offsetof(Irp, ThreadListEntry)));
}
uint32_t allocate_irp(Kernel& k, int8_t locations) {
    const uint32_t bytes = uint32_t(sizeof(Irp)) + uint32_t(locations) * uint32_t(sizeof(StackLocation)), irp = k.allocate(bytes);
    if (irp) fill_irp(k, irp, bytes, locations);
    return irp;
}
void queue_irp(Kernel& k, uint32_t irp) {
    const uint32_t head = k.ptr<Irp>(irp)->Thread + uint32_t(offsetof(EThread, IrpList));
    insert_before(k, k.ptr<ListEntry>(head)->Flink, irp + uint32_t(offsetof(Irp, ThreadListEntry)));        // the newest is the first
}
void unqueue_irp(Kernel& k, uint32_t irp) {
    const uint32_t entry = irp + uint32_t(offsetof(Irp, ThreadListEntry));
    if (is_empty(k, entry)) return;                                 // in no list
    remove_entry(k, entry);
    make_empty(k, entry);
}

NtStatus complete(X86Context& ctx, uint32_t irp, NtStatus status, uint32_t information) {
    Kernel::of(ctx).ptr<Irp>(irp)->IoStatus = {status, information};
    complete_irp(ctx, irp, 0);
    return status;
}
// The driver below gets the next location, with the device it is asked as.
NtStatus call_driver(X86Context& ctx, uint32_t device, uint32_t irp) {
    Kernel& k = Kernel::of(ctx);
    Irp& i = *k.ptr<Irp>(irp);
    if (--i.CurrentLocation <= 0) {                                 // more drivers than the request has places for
        constexpr uint32_t kBugCheck = loader::ordinal_of("KeBugCheckEx");
        x86::call_guest(ctx, k.bridge.exports().address(kBugCheck), {0x35 /* NO_MORE_IRP_STACK_LOCATIONS */, irp, 0, 0, 0});
    }
    i.CurrentStackLocation -= uint32_t(sizeof(StackLocation));
    StackLocation& l = location(k, irp);
    l.DeviceObject = device;
    const uint32_t driver = k.ptr<DeviceObject>(device)->DriverObject;
    const uint32_t routine = driver && l.MajorFunction < kMajorFunctions ? k.ptr<DriverObject>(driver)->MajorFunction[l.MajorFunction] : 0;
    if (routine) return NtStatus(x86::call_guest(ctx, routine, {device, irp}));
    k.log_once("xboxkrnl: a request (" + std::to_string(l.MajorFunction) + ") for a device without a driver: " + Kernel::hex(device) + " " + k.objects.name_of(device));
    return complete(ctx, irp, kStatusNoSuchDevice);
}

namespace {
uint32_t IoAllocateIrp(X86Context& ctx, int8_t locations) { return allocate_irp(Kernel::of(ctx), locations); }
void IoInitializeIrp(X86Context& ctx, uint32_t irp, uint16_t bytes, int8_t locations) { fill_irp(Kernel::of(ctx), irp, bytes, locations); }
void IoFreeIrp(X86Context& ctx, uint32_t irp) {
    Kernel& k = Kernel::of(ctx);
    k.ptr<Irp>(irp)->Type = 0;                                      // so that using it again is noticed
    k.free(irp);
}
void IoQueueThreadIrp(X86Context& ctx, uint32_t irp) { queue_irp(Kernel::of(ctx), irp); }
void IoMarkIrpMustComplete(X86Context& ctx, uint32_t irp) { location(Kernel::of(ctx), irp).Control |= kLocationMustComplete; }
NtStatus IofCallDriver(X86Context& ctx, uint32_t device, uint32_t irp) { return call_driver(ctx, device, irp); }
// What a driver puts where it has no routine.
NtStatus IoInvalidDeviceRequest(X86Context& ctx, uint32_t, uint32_t irp) { return complete(ctx, irp, kStatusInvalidDeviceRequest); }
}  // namespace

void add_irps(Exports& e) {
    NUE_XBOX_EXPORT(e, IoAllocateIrp);
    NUE_XBOX_EXPORT(e, IoInitializeIrp);
    NUE_XBOX_EXPORT(e, IoFreeIrp);
    NUE_XBOX_EXPORT(e, IoQueueThreadIrp);
    NUE_XBOX_EXPORT(e, IoMarkIrpMustComplete);
    NUE_XBOX_EXPORT(e, IofCallDriver);
    NUE_XBOX_EXPORT(e, IoInvalidDeviceRequest);
}

}  // namespace nue::legacy::xbox::system::io
