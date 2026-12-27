// Many may read or one may write. The counters are the title's memory and as the console has them. Who comes while a writer waits waits as well, so that readers do not keep the
// writer out for ever; when the writer is done, all the readers who waited go first.
#include "ex/read_write_lock.hpp"
#include "ex/ex.hpp"

namespace nue::legacy::xbox::system::ex {
namespace {
constexpr uint32_t kWriterTurn = offsetof(ReadWriteLock, WriterTurn), kReaderTurn = offsetof(ReadWriteLock, ReaderTurn);

void ExInitializeReadWriteLock(X86Context& ctx, uint32_t lock) {
    const auto list = [](uint32_t object) { const uint32_t head = object + uint32_t(offsetof(DispatcherHeader, WaitListHead)); return ListEntry{head, head}; };
    ReadWriteLock& l = *Kernel::of(ctx).ptr<ReadWriteLock>(lock);
    l = {-1, 0, 0, 0, {}, {}};
    l.WriterTurn.Header = {kSynchronizationEvent, 0, sizeof(KEvent) / 4, 0, 0, list(lock + kWriterTurn)};
    l.ReaderTurn.Header = {kSemaphoreObject, 0, sizeof(KSemaphore) / 4, 0, 0, list(lock + kReaderTurn)};
    l.ReaderTurn.Limit = 0x7FFFFFFF;
}
void ExAcquireReadWriteLockExclusive(X86Context& ctx, uint32_t lock) {
    Kernel& k = Kernel::of(ctx);
    ReadWriteLock& l = *k.ptr<ReadWriteLock>(lock);
    if (++l.LockCount == 0) return;
    ++l.WritersWaiting;
    k.dispatcher.wait(lock + kWriterTurn);
}
void ExAcquireReadWriteLockShared(X86Context& ctx, uint32_t lock) {
    Kernel& k = Kernel::of(ctx);
    ReadWriteLock& l = *k.ptr<ReadWriteLock>(lock);
    const bool written = l.Readers == 0, wanted = l.WritersWaiting != 0;
    if (++l.LockCount != 0 && (written || wanted)) {
        ++l.ReadersWaiting;
        k.dispatcher.wait(lock + kReaderTurn);
        return;                                                     // who let it in has counted it
    }
    ++l.Readers;
}
void ExReleaseReadWriteLock(X86Context& ctx, uint32_t lock) {
    Kernel& k = Kernel::of(ctx);
    ReadWriteLock& l = *k.ptr<ReadWriteLock>(lock);
    if (--l.LockCount == -1) { l.Readers = 0; return; }             // nobody is there any more
    if (l.Readers != 0) {
        if (--l.Readers != 0) return;                               // the last reader lets the writer in: only he can be waiting in front
    } else if (const uint32_t waiting = l.ReadersWaiting) {
        l.Readers = waiting;
        l.ReadersWaiting = 0;
        k.dispatcher.release_semaphore(lock + kReaderTurn, int32_t(waiting));
        k.processor().reschedule();
        return;
    }
    --l.WritersWaiting;
    k.dispatcher.set_event(lock + kWriterTurn);
    k.processor().reschedule();
}
}  // namespace

void add_locks(Exports& e) {
    NUE_XBOX_EXPORT(e, ExInitializeReadWriteLock);
    NUE_XBOX_EXPORT(e, ExAcquireReadWriteLockExclusive);
    NUE_XBOX_EXPORT(e, ExAcquireReadWriteLockShared);
    NUE_XBOX_EXPORT(e, ExReleaseReadWriteLock);
}

}  // namespace nue::legacy::xbox::system::ex
