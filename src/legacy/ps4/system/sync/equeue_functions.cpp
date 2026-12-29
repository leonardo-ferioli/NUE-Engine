// sceKernel...Equeue, the functions that put events into a queue, and the ones that read what came out.
#include "sync/event_queue.hpp"
#include "sync/functions.hpp"
#include "sync/objects.hpp"

namespace nue::legacy::ps4::system::sync {
namespace {

int32_t change(uint64_t queue, const KernelEvent& c) {
    checkpoint(self());
    const std::shared_ptr<EventQueue> q = find_queue(queue);
    return sce(q ? q->change(c) : kEBADF);
}
uint64_t number(int32_t id) { return uint64_t(int64_t(id)); }
int32_t remove(uint64_t queue, int32_t id, int16_t filter) { return change(queue, {number(id), filter, kEventDelete, 0, 0, 0}); }

int32_t add_descriptor_event(uint64_t queue, int32_t fd, int16_t filter, uint64_t bytes, uint64_t user) {
    if (fd < 0) return kernel_error(kEBADF);
    return change(queue, {number(fd), filter, kEventAdd, bytes ? 1u : 0u, bytes, user});                // 1: NOTE_LOWAT, not before there are so many bytes
}

}  // namespace

int32_t sceKernelCreateEqueue(uint64_t* queue, const char* name) {
    std::string kept;
    if (!queue) return kernel_error(kEINVAL);
    if (const int32_t error = copy_name(name, kept)) return kernel_error(error);
    const int32_t made = add_queue(std::move(kept));
    if (made < 0) return kernel_error(-made);
    *queue = uint64_t(made);
    return 0;
}
int32_t sceKernelDeleteEqueue(uint64_t queue) { return remove_queue(queue) ? 0 : kernel_error(kEBADF); }
int32_t sceKernelGetKqueueFromEqueue(uint64_t queue) { return find_queue(queue) ? int32_t(queue) : kernel_error(kEBADF); }

int32_t sceKernelWaitEqueue(uint64_t queue, KernelEvent* events, int32_t room, int32_t* count, const uint32_t* timeout) {
    if (count) *count = 0;
    if (!events || !count) return kernel_error(kEFAULT);
    if (room < 1) return kernel_error(kEINVAL);
    const std::shared_ptr<EventQueue> q = find_queue(queue);
    if (!q) return kernel_error(kEBADF);
    const int32_t n = q->wait(events, room, timeout ? threads::deadline_in(*timeout) : kForever);
    if (n < 0) return kernel_error(-n);
    *count = n;
    return n ? 0 : kernel_error(kETIMEDOUT);
}

int32_t sceKernelAddUserEvent(uint64_t queue, int32_t id) { return change(queue, {number(id), kFilterUser, kEventAdd, 0, 0, 0}); }
int32_t sceKernelAddUserEventEdge(uint64_t queue, int32_t id) {
    return change(queue, {number(id), kFilterUser, uint16_t(kEventAdd | kEventClear), 0, 0, 0});
}
int32_t sceKernelTriggerUserEvent(uint64_t queue, int32_t id, uint64_t user) {
    return change(queue, {number(id), kFilterUser, 0, kNoteTrigger, 0, user});
}
int32_t sceKernelDeleteUserEvent(uint64_t queue, int32_t id) { return remove(queue, id, kFilterUser); }

int32_t sceKernelAddTimerEvent(uint64_t queue, int32_t id, uint32_t microseconds, uint64_t user) {
    return change(queue, {number(id), kFilterTimer, kEventAdd, 0, microseconds / 1000, user});
}
int32_t sceKernelDeleteTimerEvent(uint64_t queue, int32_t id) { return remove(queue, id, kFilterTimer); }
int32_t sceKernelAddHRTimerEvent(uint64_t queue, int32_t id, const Timespec* from_now, uint64_t user) {
    if (!from_now) return kernel_error(kEFAULT);
    if (!threads::valid(from_now)) return kernel_error(kEINVAL);
    const bool endless = from_now->seconds > kForever / 1'000'000'000 - 1;
    const uint64_t ns = uint64_t(endless ? kForever : from_now->seconds * 1'000'000'000 + from_now->nanoseconds);
    return change(queue, {number(id), kFilterHighResolutionTimer, uint16_t(kEventAdd | kEventOneShot), 0, ns, user});
}
int32_t sceKernelDeleteHRTimerEvent(uint64_t queue, int32_t id) { return remove(queue, id, kFilterHighResolutionTimer); }

int32_t sceKernelAddReadEvent(uint64_t queue, int32_t fd, uint64_t bytes, uint64_t user) { return add_descriptor_event(queue, fd, kFilterRead, bytes, user); }
int32_t sceKernelDeleteReadEvent(uint64_t queue, int32_t fd) { return remove(queue, fd, kFilterRead); }
int32_t sceKernelAddWriteEvent(uint64_t queue, int32_t fd, uint64_t bytes, uint64_t user) { return add_descriptor_event(queue, fd, kFilterWrite, bytes, user); }
int32_t sceKernelDeleteWriteEvent(uint64_t queue, int32_t fd) { return remove(queue, fd, kFilterWrite); }
int32_t sceKernelAddFileEvent(uint64_t queue, int32_t fd, uint32_t notes, uint64_t user) {
    if (fd < 0) return kernel_error(kEBADF);
    if (notes & 0xFFFFFF90) return kernel_error(kEINVAL);
    return change(queue, {number(fd), kFilterFile, kEventAdd, notes, 0, user});
}
int32_t sceKernelDeleteFileEvent(uint64_t queue, int32_t fd) { return remove(queue, fd, kFilterFile); }

uint64_t sceKernelGetEventId(const KernelEvent* event) { return event ? event->ident : 0; }
int32_t sceKernelGetEventFilter(const KernelEvent* event) { return event ? event->filter : 0; }
uint32_t sceKernelGetEventFflags(const KernelEvent* event) { return event ? event->fflags : 0; }
int64_t sceKernelGetEventData(const KernelEvent* event) { return event ? int64_t(event->data) : 0; }
uint64_t sceKernelGetEventUserData(const KernelEvent* event) { return event ? event->user : 0; }
int32_t sceKernelGetEventError(const KernelEvent* event) { return event && event->fflags ? int32_t(0x80020000u | event->fflags) : 0; }

}  // namespace nue::legacy::ps4::system::sync
