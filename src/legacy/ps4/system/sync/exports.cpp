// system/sync: semaphores, event flags, event queues, umtx. Package ps4-kernel-sync. The functions are in functions.hpp and the files it names; here are the
// tables that images are linked against, and what the other modules reach through the bridge's services.
#include "sync/event_queue.hpp"
#include "sync/functions.hpp"
#include "module.hpp"

#include <cstddef>

namespace nue::legacy::ps4::system {
namespace sync {
namespace {

const char kNamed[] = "found by its name only if it was created with attribute 0x100";
const char kAsked[] = "a socket is asked every two milliseconds while somebody waits, and says that there is something, not how much";
const char kLock[] = "the order of priorities is not lent to the owner of a lock";

const Export kPosix[] = {
    NUE_PS4_EXPORT(sem_init), NUE_PS4_EXPORT(sem_destroy), NUE_PS4_EXPORT(sem_wait), NUE_PS4_EXPORT(sem_trywait), NUE_PS4_EXPORT(sem_timedwait),
    NUE_PS4_EXPORT(sem_reltimedwait_np), NUE_PS4_EXPORT(sem_post), NUE_PS4_EXPORT(sem_getvalue),
    NUE_PS4_EXPORT_NOTE(sem_open, "names of this process only"), NUE_PS4_EXPORT(sem_close), NUE_PS4_EXPORT(sem_unlink),
    NUE_PS4_EXPORT_NOTE(sem_setname, "its arguments are written down nowhere"), NUE_PS4_EXPORT(kqueue),
    NUE_PS4_EXPORT_NOTE(kevent, "no events of processes, signals and asynchronous operations"), NUE_PS4_EXPORT_NOTE(_umtx_op, kLock),
};

const Export kKernel[] = {
    // semaphores
    NUE_PS4_EXPORT(sceKernelCreateSema), NUE_PS4_EXPORT(sceKernelDeleteSema), NUE_PS4_EXPORT(sceKernelWaitSema), NUE_PS4_EXPORT(sceKernelPollSema),
    NUE_PS4_EXPORT(sceKernelSignalSema), NUE_PS4_EXPORT(sceKernelCancelSema), NUE_PS4_EXPORT_NOTE(sceKernelOpenSema, kNamed),
    NUE_PS4_EXPORT(sceKernelCloseSema), NUE_PS4_EXPORT(scePthreadSemInit), NUE_PS4_EXPORT(scePthreadSemDestroy), NUE_PS4_EXPORT(scePthreadSemWait),
    NUE_PS4_EXPORT(scePthreadSemTrywait), NUE_PS4_EXPORT(scePthreadSemTimedwait), NUE_PS4_EXPORT(scePthreadSemPost), NUE_PS4_EXPORT(scePthreadSemGetvalue),
    // event flags
    NUE_PS4_EXPORT(sceKernelCreateEventFlag), NUE_PS4_EXPORT(sceKernelDeleteEventFlag), NUE_PS4_EXPORT(sceKernelWaitEventFlag),
    NUE_PS4_EXPORT(sceKernelPollEventFlag), NUE_PS4_EXPORT(sceKernelSetEventFlag), NUE_PS4_EXPORT(sceKernelClearEventFlag),
    NUE_PS4_EXPORT(sceKernelCancelEventFlag), NUE_PS4_EXPORT_NOTE(sceKernelOpenEventFlag, kNamed), NUE_PS4_EXPORT(sceKernelCloseEventFlag),
    // event queues
    NUE_PS4_EXPORT(sceKernelCreateEqueue), NUE_PS4_EXPORT(sceKernelDeleteEqueue), NUE_PS4_EXPORT(sceKernelWaitEqueue),
    NUE_PS4_EXPORT_NOTE(sceKernelGetKqueueFromEqueue, "the same number: every queue is one of kqueue's"), NUE_PS4_EXPORT(sceKernelAddUserEvent),
    NUE_PS4_EXPORT(sceKernelAddUserEventEdge), NUE_PS4_EXPORT(sceKernelTriggerUserEvent), NUE_PS4_EXPORT(sceKernelDeleteUserEvent),
    NUE_PS4_EXPORT(sceKernelAddTimerEvent), NUE_PS4_EXPORT(sceKernelDeleteTimerEvent), NUE_PS4_EXPORT(sceKernelAddHRTimerEvent),
    NUE_PS4_EXPORT(sceKernelDeleteHRTimerEvent), NUE_PS4_EXPORT_NOTE(sceKernelAddReadEvent, kAsked), NUE_PS4_EXPORT(sceKernelDeleteReadEvent),
    NUE_PS4_EXPORT_NOTE(sceKernelAddWriteEvent, kAsked), NUE_PS4_EXPORT(sceKernelDeleteWriteEvent),
    NUE_PS4_EXPORT_NOTE(sceKernelAddFileEvent, "what happens to a file through the title's own functions"), NUE_PS4_EXPORT(sceKernelDeleteFileEvent),
    NUE_PS4_EXPORT(sceKernelGetEventId), NUE_PS4_EXPORT(sceKernelGetEventFilter), NUE_PS4_EXPORT(sceKernelGetEventFflags),
    NUE_PS4_EXPORT(sceKernelGetEventData), NUE_PS4_EXPORT(sceKernelGetEventUserData), NUE_PS4_EXPORT(sceKernelGetEventError),
    // what the system and its tools have for themselves: named, so that a title that asks for one says which
    NUE_PS4_MISSING("sceKernelAddGpuExceptionEvent"), NUE_PS4_MISSING("sceKernelDeleteGpuExceptionEvent"), NUE_PS4_MISSING("sceKernelAddCpumodeEvent"),
    NUE_PS4_MISSING("sceKernelDeleteCpumodeEvent"), NUE_PS4_MISSING("__sys_kqueueex"), NUE_PS4_MISSING("__sys_osem_open"),
    NUE_PS4_MISSING("__sys_osem_close"), NUE_PS4_MISSING("ksem_init"), NUE_PS4_MISSING("ksem_destroy"), NUE_PS4_MISSING("ksem_open"),
    NUE_PS4_MISSING("ksem_close"), NUE_PS4_MISSING("ksem_unlink"), NUE_PS4_MISSING("ksem_post"), NUE_PS4_MISSING("ksem_wait"),
    NUE_PS4_MISSING("ksem_trywait"), NUE_PS4_MISSING("ksem_timedwait"), NUE_PS4_MISSING("ksem_getvalue"),
};

template <size_t N> void add(const char* library, const Export (&table)[N]) { add_library(library, "libkernel", table, N); }

// The graphics part puts its events in as kevent would, and names the ones it takes out by number and filter.
int32_t add_event(uint64_t queue, const KernelEvent& event) {
    const std::shared_ptr<EventQueue> q = find_queue(queue);
    const int32_t error = q ? q->change(event) : kEBADF;
    return error ? kernel_error(error) : 0;
}
int32_t delete_event(uint64_t queue, uint64_t ident, int16_t filter) { return add_event(queue, {ident, filter, kEventDelete, 0, 0, 0}); }

}  // namespace
}  // namespace sync

void add_sync(Services& s) {
    using namespace sync;
    for (const char* library : {"libkernel", "libkernel_unity"}) { add(library, kPosix); add(library, kKernel); }
    for (const char* library : {"libScePosix", "libkernel_psmkit"}) add(library, kPosix);
    s.add_event = &add_event;
    s.delete_event = &delete_event;
    s.trigger_event = &trigger_event;
}

}  // namespace nue::legacy::ps4::system
