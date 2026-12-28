// KQUEUE: entries that a group of threads works off, of which only so many may work at once. A thread that took an entry counts as working until it asks for the next one
// or waits for something else; the queue then lets another one in. Under a completion port lies one of these.
#include "ke/dispatcher_impl.hpp"

namespace nue::legacy::xbox::system {
using namespace ke;
namespace {
constexpr uint32_t kEntries = uint32_t(offsetof(KQueue, EntryListHead)), kThreads = uint32_t(offsetof(KQueue, ThreadListHead));
constexpr uint32_t kLink = uint32_t(offsetof(KThread, QueueListEntry));
uint32_t take_first(Kernel& k, uint32_t queue) {
    const uint32_t entry = k.ptr<ListEntry>(queue + kEntries)->Flink;
    remove_entry(k, entry);
    k.ptr<ListEntry>(entry)->Flink = 0;
    --k.ptr<KQueue>(queue)->Header.SignalState;
    return entry;
}
}  // namespace

// Who came last goes first: what it worked with is still in the cache.
void Dispatcher::Impl::give_entries(uint32_t queue) {
    const KQueue& q = *k.ptr<KQueue>(queue);
    while (int32_t(q.CurrentCount) < int32_t(q.MaximumCount) && !is_empty(k, queue + kEntries)) {
        const auto list = waiting.find(plain(queue));
        if (list == waiting.end()) return;
        Waiter* last = nullptr;
        for (Waiter* w : list->second) if (w->queue) last = w;
        if (!last) return;
        end(*last, Waiter::State::Over, take_first(k, queue));      // counts it in
    }
}
void Dispatcher::Impl::leave_queue(uint32_t queue) {
    --k.ptr<KQueue>(queue)->CurrentCount;
    give_entries(queue);
}
void Dispatcher::Impl::detach_queue(Thread& t) {
    const uint32_t queue = std::exchange(block_of(t).Queue, 0u);
    if (!queue) return;
    remove_entry(k, t.kthread + kLink);
    leave_queue(queue);
}

int32_t Dispatcher::insert_queue(uint32_t queue, uint32_t entry, bool at_head) {
    queue = plain(queue);
    KQueue& q = *kernel_.ptr<KQueue>(queue);
    const int32_t before = q.Header.SignalState++;
    insert_before(kernel_, at_head ? q.EntryListHead.Flink : queue + kEntries, entry);
    signaled(queue);
    return before;
}
uint32_t Dispatcher::remove_queue(uint32_t queue, const int64_t* timeout, WaitMode mode) {
    Impl& i = *impl_;
    queue = plain(queue);
    Thread& t = kernel_.processor().current();
    KThread& self = i.block_of(t);
    KQueue& q = *kernel_.ptr<KQueue>(queue);
    const bool user = mode == WaitMode::User;
    if (self.Queue == queue) --q.CurrentCount;                      // done with the entry it had
    else {
        i.detach_queue(t);
        self.Queue = queue;
        insert_before(kernel_, queue + kThreads, t.kthread + kLink);
    }
    if (i.begin(t)) t.ctx.pending.store(1);                         // whoever is ready since then: at the next safe point, if this does not wait
    const int64_t given = timeout ? *timeout : 0;
    uint64_t until = deadline(timeout);
    for (;;) {
        if (i.next_kernel_apc(t)) {
            ++q.CurrentCount;
            run_kernel_apcs();
            --q.CurrentCount;
        }
        if (!is_empty(kernel_, queue + kEntries) && int32_t(q.CurrentCount) < int32_t(q.MaximumCount)) {
            ++q.CurrentCount;
            return take_first(kernel_, queue);
        }
        const bool apc = user && self.ApcState.UserApcPending;
        if (apc || until <= kernel_.processor().now()) {
            ++q.CurrentCount;
            if (apc) i.run_user_apcs(t);
            return uint32_t(apc ? kStatusUserApc : kStatusTimeout);
        }
        Impl::Waiter w{t, {&queue, 1}, false, false, user, true, given > 0 ? given : 0};
        i.sleep(w, until);
        if (w.state == Impl::Waiter::State::Over) return w.result;
        --q.CurrentCount;                                           // end() counted it in
        if (given > 0) until = deadline(&given);
    }
}
uint32_t Dispatcher::end_queue(uint32_t queue) {
    queue = plain(queue);
    Kernel& k = kernel_;
    const uint32_t threads = queue + kThreads, entries = queue + kEntries;
    while (!is_empty(k, threads)) {
        const uint32_t link = k.ptr<ListEntry>(threads)->Flink;
        remove_entry(k, link);
        k.ptr<KThread>(link - kLink)->Queue = 0;
    }
    if (is_empty(k, entries)) return 0;
    const uint32_t first = k.ptr<ListEntry>(entries)->Flink;
    remove_entry(k, entries);                                       // the rest is a circle without a head
    make_empty(k, entries);
    k.ptr<KQueue>(queue)->Header.SignalState = 0;
    return first;
}

}  // namespace nue::legacy::xbox::system
