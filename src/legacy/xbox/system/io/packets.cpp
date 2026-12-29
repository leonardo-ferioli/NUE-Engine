// For a driver that works on one request at a time: IoStartPacket gives it to the driver's StartIo routine, or lets it wait in the device's queue. When the driver is done with one it
// asks for the next. All of it at IRQL 2, where the driver's DPC cannot come in between.
#include "io/irps.hpp"

#include <initializer_list>

namespace nue::legacy::xbox::system::io {
namespace {
uint32_t queue_of(uint32_t device) { return device + uint32_t(offsetof(DeviceObject, DeviceQueue)); }
template <uint32_t Ordinal> uint32_t call(X86Context& ctx, std::initializer_list<uint32_t> arguments) {
    static_assert(Ordinal != 0);
    return x86::call_guest(ctx, Kernel::of(ctx).bridge.exports().address(Ordinal), arguments);
}
void start(X86Context& ctx, uint32_t device, uint32_t irp) {
    Kernel& k = Kernel::of(ctx);
    DeviceObject& d = *k.ptr<DeviceObject>(device);
    d.CurrentIrp = irp;
    if (!irp) return;                                               // idle from here on
    const uint32_t routine = d.DriverObject ? k.ptr<DriverObject>(d.DriverObject)->StartIo : 0;
    if (routine) { x86::call_guest(ctx, routine, {device, irp}); return; }
    k.log_once("xboxkrnl: IoStartPacket for the device " + Kernel::hex(device) + ", whose driver has no StartIo");
    d.CurrentIrp = 0;
    complete(ctx, irp, kStatusNoSuchDevice);
}

void IoStartPacket(X86Context& ctx, uint32_t device, uint32_t irp, Guest<uint32_t> key) {
    Kernel& k = Kernel::of(ctx);
    const uint8_t before = k.processor().raise_irql(kDispatchLevel);
    const uint32_t entry = irp + kIrpTail;
    const uint8_t waits = uint8_t(key ? call<loader::ordinal_of("KeInsertByKeyDeviceQueue")>(ctx, {queue_of(device), entry, *k.ptr(key)})
                                      : call<loader::ordinal_of("KeInsertDeviceQueue")>(ctx, {queue_of(device), entry}));
    if (!waits) start(ctx, device, irp);
    k.processor().lower_irql(before);
}
void next(X86Context& ctx, uint32_t device, bool by_key, uint32_t key) {
    Kernel& k = Kernel::of(ctx);
    const uint8_t before = k.processor().raise_irql(kDispatchLevel);
    const uint32_t entry = by_key ? call<loader::ordinal_of("KeRemoveByKeyDeviceQueue")>(ctx, {queue_of(device), key}) : call<loader::ordinal_of("KeRemoveDeviceQueue")>(ctx, {queue_of(device)});
    start(ctx, device, entry ? entry - kIrpTail : 0);
    k.processor().lower_irql(before);
}
void IoStartNextPacket(X86Context& ctx, uint32_t device) { next(ctx, device, false, 0); }
void IoStartNextPacketByKey(X86Context& ctx, uint32_t device, uint32_t key) { next(ctx, device, true, key); }
}  // namespace

void add_packets(Exports& e) {
    NUE_XBOX_EXPORT(e, IoStartPacket);
    NUE_XBOX_EXPORT(e, IoStartNextPacket);
    NUE_XBOX_EXPORT(e, IoStartNextPacketByKey);
}

}  // namespace nue::legacy::xbox::system::io
