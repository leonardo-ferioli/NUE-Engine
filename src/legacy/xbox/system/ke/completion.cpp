// I/O completion ports: a KQUEUE with a handle, whose entries are packets. A packet lies in the kernel's pool from the end of the request until somebody takes it.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system {
namespace {
struct Packet {
    ListEntry Entry;
    uint32_t Key, ApcContext;
    IoStatusBlock Status;
};
}  // namespace

bool Dispatcher::post_completion(uint32_t port, uint32_t key, uint32_t apc_context, NtStatus status, uint32_t information) {
    const uint32_t packet = kernel_.allocate(sizeof(Packet));
    if (!packet) return false;
    *kernel_.ptr<Packet>(packet) = {{}, key, apc_context, {status, information}};
    insert_queue(port, packet, false);
    return true;
}

namespace ke {
namespace {
NtStatus NtCreateIoCompletion(X86Context& ctx, Guest<uint32_t> handle, uint32_t, Guest<ObjectAttributes> attributes, uint32_t threads) {
    Kernel& k = Kernel::of(ctx);
    return make_object(k, ObjectType::IoCompletion, sizeof(KQueue), attributes, handle, [&](uint32_t body) { fill_queue(k, body, threads); });
}
NtStatus IoSetIoCompletion(X86Context& ctx, uint32_t port, uint32_t key, uint32_t apc_context, NtStatus status, uint32_t information) {
    Kernel& k = Kernel::of(ctx);
    if (!k.dispatcher.post_completion(port, key, apc_context, status, information)) return kStatusInsufficientResources;
    k.processor().reschedule();
    return kStatusSuccess;
}
NtStatus NtSetIoCompletion(X86Context& ctx, uint32_t handle, uint32_t key, uint32_t apc_context, NtStatus status, uint32_t information) {
    const Held port(Kernel::of(ctx), handle, ObjectType::IoCompletion);
    return port.status != kStatusSuccess ? port.status : IoSetIoCompletion(ctx, port.body, key, apc_context, status, information);
}
NtStatus NtRemoveIoCompletion(X86Context& ctx, uint32_t handle, Guest<uint32_t> key, Guest<uint32_t> apc_context, Guest<IoStatusBlock> status, Guest<int64_t> timeout) {
    Kernel& k = Kernel::of(ctx);
    const Held port(k, handle, ObjectType::IoCompletion);
    if (port.status != kStatusSuccess) return port.status;
    const uint32_t packet = k.dispatcher.remove_queue(port.body, k.ptr(timeout), WaitMode::Kernel);
    if (packet == uint32_t(kStatusTimeout) || packet == uint32_t(kStatusUserApc)) return NtStatus(packet);
    const Packet p = *k.ptr<Packet>(packet);
    k.free(packet);
    *k.ptr(key) = p.Key;
    *k.ptr(apc_context) = p.ApcContext;
    *k.ptr(status) = p.Status;
    return kStatusSuccess;
}
NtStatus NtQueryIoCompletion(X86Context& ctx, uint32_t handle, Guest<int32_t> depth) {
    Kernel& k = Kernel::of(ctx);
    const Held port(k, handle, ObjectType::IoCompletion);
    if (port.status != kStatusSuccess) return port.status;
    *k.ptr(depth) = k.ptr<KQueue>(port.body)->Header.SignalState;
    return kStatusSuccess;
}
}  // namespace

void add_completion_ports(Kernel& k) {
    k.objects.on_delete(ObjectType::IoCompletion, [&k](uint32_t body) {
        const uint32_t entries = body + uint32_t(offsetof(KQueue, EntryListHead));
        while (!is_empty(k, entries)) {
            const uint32_t packet = k.ptr<ListEntry>(entries)->Flink;
            remove_entry(k, packet);
            k.free(packet);
        }
        k.dispatcher.end_queue(body);                               // its threads belong to it no longer
    });
    Exports& e = k.bridge.exports();
    NUE_XBOX_EXPORT(e, NtCreateIoCompletion);
    NUE_XBOX_EXPORT(e, IoSetIoCompletion);
    NUE_XBOX_EXPORT(e, NtSetIoCompletion);
    NUE_XBOX_EXPORT(e, NtRemoveIoCompletion);
    NUE_XBOX_EXPORT(e, NtQueryIoCompletion);
}
}  // namespace ke

}  // namespace nue::legacy::xbox::system
