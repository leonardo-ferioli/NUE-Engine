// KeInsertQueue and its family. The work is in queues.cpp.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {

void fill_queue(Kernel& k, uint32_t queue, uint32_t threads) {
    fill_header(k, queue, kQueueObject, sizeof(KQueue), 0);
    KQueue& q = *k.ptr<KQueue>(queue);
    q.CurrentCount = 0;
    q.MaximumCount = threads ? threads : 1;                         // as many as there are processors
    make_empty(k, queue + uint32_t(offsetof(KQueue, EntryListHead)));
    make_empty(k, queue + uint32_t(offsetof(KQueue, ThreadListHead)));
}

namespace {
void KeInitializeQueue(X86Context& ctx, Guest<KQueue> queue, uint32_t threads) { fill_queue(Kernel::of(ctx), plain(queue.address), threads); }
int32_t insert(X86Context& ctx, uint32_t queue, uint32_t entry, bool at_head) {
    Kernel& k = Kernel::of(ctx);
    const int32_t before = k.dispatcher.insert_queue(queue, entry, at_head);
    k.processor().reschedule();
    return before;
}
int32_t KeInsertQueue(X86Context& ctx, uint32_t queue, uint32_t entry) { return insert(ctx, queue, entry, false); }
int32_t KeInsertHeadQueue(X86Context& ctx, uint32_t queue, uint32_t entry) { return insert(ctx, queue, entry, true); }
uint32_t KeRemoveQueue(X86Context& ctx, uint32_t queue, uint8_t mode, Guest<int64_t> timeout) {
    Kernel& k = Kernel::of(ctx);
    return k.dispatcher.remove_queue(queue, k.ptr(timeout), mode_of(mode));
}
uint32_t KeRundownQueue(X86Context& ctx, uint32_t queue) { return Kernel::of(ctx).dispatcher.end_queue(queue); }
}  // namespace

void add_queues(Exports& e) {
    NUE_XBOX_EXPORT(e, KeInitializeQueue);
    NUE_XBOX_EXPORT(e, KeInsertQueue);
    NUE_XBOX_EXPORT(e, KeInsertHeadQueue);
    NUE_XBOX_EXPORT(e, KeRemoveQueue);
    NUE_XBOX_EXPORT(e, KeRundownQueue);
}

}  // namespace nue::legacy::xbox::system::ke
