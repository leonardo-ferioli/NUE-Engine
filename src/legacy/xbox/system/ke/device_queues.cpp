// Device queues: requests that wait for a device that is busy with another one. Nobody waits here; the driver asks for the next one when it is done.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
struct KDeviceQueue { int16_t Type; uint8_t Size, Busy; ListEntry DeviceListHead; };
struct KDeviceQueueEntry { ListEntry DeviceListEntry; uint32_t SortKey; uint8_t Inserted, Padding[3]; };
static_assert(sizeof(KDeviceQueue) == 12 && sizeof(KDeviceQueueEntry) == 16);
uint32_t list_of(uint32_t queue) { return queue + uint32_t(offsetof(KDeviceQueue, DeviceListHead)); }

void KeInitializeDeviceQueue(X86Context& ctx, Guest<KDeviceQueue> queue) {
    Kernel& k = Kernel::of(ctx);
    *k.ptr(queue) = {kDeviceQueueObject, uint8_t(sizeof(KDeviceQueue)), 0, {}};
    make_empty(k, list_of(queue.address));
}

// A device that is free takes the request itself: false, and it is busy from now on.
uint8_t insert(Kernel& k, uint32_t queue, uint32_t entry, uint32_t place) {
    KDeviceQueue& q = *k.ptr<KDeviceQueue>(queue);
    KDeviceQueueEntry& e = *k.ptr<KDeviceQueueEntry>(entry);
    e.Inserted = q.Busy != 0;
    q.Busy = 1;
    if (e.Inserted) insert_before(k, place, entry);
    return e.Inserted;
}
uint8_t KeInsertDeviceQueue(X86Context& ctx, uint32_t queue, uint32_t entry) { return insert(Kernel::of(ctx), queue, entry, list_of(queue)); }
uint8_t KeInsertByKeyDeviceQueue(X86Context& ctx, uint32_t queue, uint32_t entry, uint32_t key) {
    Kernel& k = Kernel::of(ctx);
    k.ptr<KDeviceQueueEntry>(entry)->SortKey = key;
    uint32_t place = k.ptr<ListEntry>(list_of(queue))->Flink;       // behind those with the same key
    while (place != list_of(queue) && k.ptr<KDeviceQueueEntry>(place)->SortKey <= key) place = k.ptr<ListEntry>(place)->Flink;
    return insert(k, queue, entry, place);
}

uint32_t take(Kernel& k, uint32_t entry) {
    remove_entry(k, entry);
    k.ptr<KDeviceQueueEntry>(entry)->Inserted = 0;
    return entry;
}
// The next request, or the device is free. By key: the first from that key on, and at the end from the beginning again, as a disk's head moves.
uint32_t next(Kernel& k, uint32_t queue, uint32_t key) {
    const uint32_t head = list_of(queue);
    if (is_empty(k, head)) {
        k.ptr<KDeviceQueue>(queue)->Busy = 0;
        return 0;
    }
    const uint32_t first = k.ptr<ListEntry>(head)->Flink;
    for (uint32_t e = first; e != head; e = k.ptr<ListEntry>(e)->Flink) if (k.ptr<KDeviceQueueEntry>(e)->SortKey >= key) return take(k, e);
    return take(k, first);
}
uint32_t KeRemoveDeviceQueue(X86Context& ctx, uint32_t queue) { return next(Kernel::of(ctx), queue, 0); }
uint32_t KeRemoveByKeyDeviceQueue(X86Context& ctx, uint32_t queue, uint32_t key) { return next(Kernel::of(ctx), queue, key); }
uint8_t KeRemoveEntryDeviceQueue(X86Context& ctx, uint32_t, uint32_t entry) {
    Kernel& k = Kernel::of(ctx);
    if (!k.ptr<KDeviceQueueEntry>(entry)->Inserted) return 0;
    take(k, entry);
    return 1;
}
}  // namespace

void add_device_queues(Exports& e) {
    NUE_XBOX_EXPORT(e, KeInitializeDeviceQueue);
    NUE_XBOX_EXPORT(e, KeInsertDeviceQueue);
    NUE_XBOX_EXPORT(e, KeInsertByKeyDeviceQueue);
    NUE_XBOX_EXPORT(e, KeRemoveDeviceQueue);
    NUE_XBOX_EXPORT(e, KeRemoveByKeyDeviceQueue);
    NUE_XBOX_EXPORT(e, KeRemoveEntryDeviceQueue);
}

}  // namespace nue::legacy::xbox::system::ke
