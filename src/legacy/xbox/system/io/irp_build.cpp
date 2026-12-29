// Requests for a device, filled in by the kernel. The synchronous ones tell the caller through an event and a status block, and are among the thread's until they end; the caller hands
// them to the driver with IofCallDriver, waits when that says STATUS_PENDING, and never frees them. Of an asynchronous one the caller hears in a completion routine.
#include "io/irps.hpp"

#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
// Locations: one for each driver. A device says how many are below it.
uint32_t new_irp(Kernel& k, uint32_t device, uint32_t event, uint32_t status_block) {
    const uint32_t irp = allocate_irp(k, k.ptr<DeviceObject>(device)->StackSize);
    if (!irp) return 0;
    Irp& i = *k.ptr<Irp>(irp);
    i.Thread = k.processor().current().kthread;
    i.UserEvent = event;
    i.UserIosb = status_block;
    return irp;
}
uint32_t file_system_request(Kernel& k, uint32_t major, uint32_t device, uint32_t buffer, uint32_t bytes, Guest<int64_t> offset, uint32_t event, uint32_t status_block) {
    const uint32_t irp = new_irp(k, device, event, status_block);
    if (!irp) return 0;
    StackLocation& l = next_location(k, irp);
    l.MajorFunction = uint8_t(major);
    if (major != kMajorRead && major != kMajorWrite) return irp;    // a flush, a shutdown: nothing more to say
    k.ptr<Irp>(irp)->UserBuffer = buffer;
    const uint64_t from = offset ? uint64_t(*k.ptr(offset)) : 0;
    l.Parameters[0] = bytes;                                        // Parameters.Read: Length, BufferOffset, ByteOffset
    l.Parameters[2] = uint32_t(from);
    l.Parameters[3] = uint32_t(from >> 32);
    return irp;
}
uint32_t control_request(Kernel& k, uint32_t code, uint32_t device, uint32_t in, uint32_t in_bytes, uint32_t out, uint32_t out_bytes, bool internal, uint32_t event, uint32_t status_block) {
    const uint32_t irp = new_irp(k, device, event, status_block);
    if (!irp) return 0;
    StackLocation& l = next_location(k, irp);
    l.MajorFunction = internal ? kMajorInternalControl : kMajorDeviceControl;
    k.ptr<Irp>(irp)->UserBuffer = out;
    l.Parameters[0] = out_bytes;                                    // Parameters.DeviceIoControl
    l.Parameters[1] = in;
    l.Parameters[2] = in_bytes;
    l.Parameters[3] = code;
    return irp;
}

uint32_t IoBuildAsynchronousFsdRequest(X86Context& ctx, uint32_t major, uint32_t device, uint32_t buffer, uint32_t bytes, Guest<int64_t> offset, uint32_t status_block) {
    return file_system_request(Kernel::of(ctx), major, device, buffer, bytes, offset, 0, status_block);
}
uint32_t IoBuildSynchronousFsdRequest(X86Context& ctx, uint32_t major, uint32_t device, uint32_t buffer, uint32_t bytes, Guest<int64_t> offset, uint32_t event, uint32_t status_block) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t irp = file_system_request(k, major, device, buffer, bytes, offset, event, status_block);
    if (irp) queue_irp(k, irp);
    return irp;
}
uint32_t IoBuildDeviceIoControlRequest(X86Context& ctx, uint32_t code, uint32_t device, uint32_t in, uint32_t in_bytes, uint32_t out, uint32_t out_bytes, uint8_t internal, uint32_t event,
                                       uint32_t status_block) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t irp = control_request(k, code, device, in, in_bytes, out, out_bytes, internal, event, status_block);
    if (irp) queue_irp(k, irp);
    return irp;
}

// Built, handed over and waited for. The event and the status block lie on the caller's stack, below what it has there.
template <class Build> NtStatus ask(X86Context& ctx, uint32_t device, uint32_t* information, const Build& build) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t before = ctx.esp.u32, block = (before - uint32_t(sizeof(IoStatusBlock))) & ~7u, event = block - uint32_t(sizeof(KEvent));
    ctx.esp.u32 = event;
    ke::fill_header(k, event, kNotificationEvent, sizeof(KEvent), 0);
    *k.ptr<IoStatusBlock>(block) = {};
    NtStatus status = kStatusInsufficientResources;
    if (const uint32_t irp = build(k, event, block)) {
        queue_irp(k, irp);
        status = call_driver(ctx, device, irp);
        if (status == kStatusPending) {
            k.dispatcher.wait(event);
            status = k.ptr<IoStatusBlock>(block)->Status;
        }
        if (information) *information = k.ptr<IoStatusBlock>(block)->Information;
    }
    ctx.esp.u32 = before;
    return status;
}
NtStatus IoSynchronousFsdRequest(X86Context& ctx, uint32_t major, uint32_t device, uint32_t buffer, uint32_t bytes, Guest<int64_t> offset) {
    return ask(ctx, device, nullptr, [&](Kernel& k, uint32_t event, uint32_t block) { return file_system_request(k, major, device, buffer, bytes, offset, event, block); });
}
NtStatus IoSynchronousDeviceIoControlRequest(X86Context& ctx, uint32_t code, uint32_t device, uint32_t in, uint32_t in_bytes, uint32_t out, uint32_t out_bytes, Guest<uint32_t> returned,
                                             uint8_t internal) {
    return ask(ctx, device, Kernel::of(ctx).ptr(returned),
               [&](Kernel& k, uint32_t event, uint32_t block) { return control_request(k, code, device, in, in_bytes, out, out_bytes, internal, event, block); });
}
}  // namespace

void add_irp_building(Exports& e) {
    NUE_XBOX_EXPORT(e, IoBuildAsynchronousFsdRequest);
    NUE_XBOX_EXPORT(e, IoBuildSynchronousFsdRequest);
    NUE_XBOX_EXPORT(e, IoBuildDeviceIoControlRequest);
    NUE_XBOX_EXPORT(e, IoSynchronousFsdRequest);
    NUE_XBOX_EXPORT(e, IoSynchronousDeviceIoControlRequest);
}

}  // namespace nue::legacy::xbox::system::io
