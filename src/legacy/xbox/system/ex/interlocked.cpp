// Read, change and write without anybody in between. On this one processor nothing comes in between two instructions of a kernel function, so the plain way is the right one.
#include "ex/ex.hpp"
#include "ex/lists.hpp"

#include <cstring>

namespace nue::legacy::xbox::system::ex {
namespace {
// A 64-bit integer of the title lies on 4 bytes when its compiler put it on the stack.
int64_t load(Kernel& k, uint32_t address) { int64_t v; std::memcpy(&v, k.ptr<uint8_t>(address), 8); return v; }
void store(Kernel& k, uint32_t address, int64_t v) { std::memcpy(k.ptr<uint8_t>(address), &v, 8); }
int64_t sum(int64_t a, int64_t b) { return int64_t(uint64_t(a) + uint64_t(b)); }

// ---- 64-bit integers
int64_t ExInterlockedAddLargeInteger(X86Context& ctx, uint32_t addend, int64_t increment, uint32_t) {      // the last one is a spin lock for more processors
    Kernel& k = Kernel::of(ctx);
    const int64_t before = load(k, addend);
    store(k, addend, sum(before, increment));
    return before;
}
void ExInterlockedAddLargeStatistic(X86Context& ctx, uint32_t addend, uint32_t increment) {
    Kernel& k = Kernel::of(ctx);
    store(k, addend, sum(load(k, addend), int64_t(increment)));
}
int64_t ExInterlockedCompareExchange64(X86Context& ctx, uint32_t destination, uint32_t exchange, uint32_t comparand) {
    Kernel& k = Kernel::of(ctx);
    const int64_t before = load(k, destination);
    if (before == load(k, comparand)) store(k, destination, load(k, exchange));
    return before;
}

// ---- lists in both directions: the neighbour from before, 0 when the list was empty
uint32_t ExfInterlockedInsertHeadList(X86Context& ctx, uint32_t head, uint32_t entry) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t first = k.ptr<ListEntry>(head)->Flink;
    insert_before(k, first, entry);
    return first == head ? 0 : first;
}
uint32_t ExfInterlockedInsertTailList(X86Context& ctx, uint32_t head, uint32_t entry) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t last = k.ptr<ListEntry>(head)->Blink;
    insert_before(k, head, entry);
    return last == head ? 0 : last;
}
uint32_t ExfInterlockedRemoveHeadList(X86Context& ctx, uint32_t head) {
    Kernel& k = Kernel::of(ctx);
    if (is_empty(k, head)) return 0;
    const uint32_t first = k.ptr<ListEntry>(head)->Flink;
    remove_entry(k, first);
    return first;
}

// ---- lists in one direction. Their head is 8 bytes that change in one piece: the first entry, how many there are, and a number that goes up so that a head which was the
// same twice is not taken for one that never changed
struct SListHead { uint32_t Next; uint16_t Depth, Sequence; };

uint32_t InterlockedPushEntrySList(X86Context& ctx, uint32_t head, uint32_t entry) {
    Kernel& k = Kernel::of(ctx);
    SListHead& h = *k.ptr<SListHead>(head);
    const uint32_t before = h.Next;
    *k.ptr<uint32_t>(entry) = before;
    h = {entry, uint16_t(h.Depth + 1), uint16_t(h.Sequence + 1)};
    return before;
}
uint32_t InterlockedPopEntrySList(X86Context& ctx, uint32_t head) {
    Kernel& k = Kernel::of(ctx);
    SListHead& h = *k.ptr<SListHead>(head);
    const uint32_t first = h.Next;
    if (!first) return 0;
    h.Next = *k.ptr<uint32_t>(first);
    --h.Depth;
    return first;
}
uint32_t InterlockedFlushSList(X86Context& ctx, uint32_t head) {
    SListHead& h = *Kernel::of(ctx).ptr<SListHead>(head);
    const uint32_t first = h.Next;
    h.Next = 0;
    h.Depth = 0;
    return first;
}
}  // namespace

void add_interlocked(Exports& e) {
    NUE_XBOX_EXPORT(e, ExInterlockedAddLargeInteger);
    NUE_XBOX_EXPORT(e, ExInterlockedAddLargeStatistic);
    NUE_XBOX_EXPORT(e, ExInterlockedCompareExchange64);
    NUE_XBOX_EXPORT(e, ExfInterlockedInsertHeadList);
    NUE_XBOX_EXPORT(e, ExfInterlockedInsertTailList);
    NUE_XBOX_EXPORT(e, ExfInterlockedRemoveHeadList);
    NUE_XBOX_EXPORT(e, InterlockedPushEntrySList);
    NUE_XBOX_EXPORT(e, InterlockedPopEntrySList);
    NUE_XBOX_EXPORT(e, InterlockedFlushSList);
}

}  // namespace nue::legacy::xbox::system::ex
