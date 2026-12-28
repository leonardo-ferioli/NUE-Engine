#include "ps/process.hpp"

#include "ex/lists.hpp"

namespace nue::legacy::xbox::system::ps {
namespace {
struct ProcessBlock { uint32_t address = 0; };
struct PsStatistics { uint32_t Length, ThreadCount, HandleCount; };

// The handles are counted by asking for each number up to the one that a new handle gets.
uint32_t count_handles(Kernel& k) {
    const uint32_t event = k.objects.create(ObjectType::Event, sizeof(KEvent));
    if (!event) return 0;
    const uint32_t next = k.objects.open(event);
    uint32_t count = 0, body = 0;
    for (uint32_t h = 4; h < next; h += 4) if (k.objects.find(h, ObjectType::Any, body) == kStatusSuccess) ++count;
    k.objects.close(next);
    k.objects.dereference(event);
    return count;
}
NtStatus PsQueryStatistics(X86Context& ctx, Guest<PsStatistics> out) {
    Kernel& k = Kernel::of(ctx);
    PsStatistics& s = *k.ptr(out);
    if (s.Length != sizeof(PsStatistics)) return kStatusInvalidParameter;
    const uint32_t head = process(k) + uint32_t(offsetof(KProcess, ThreadListHead));
    s.ThreadCount = 0;
    for (uint32_t e = k.ptr<ListEntry>(head)->Flink; e != head; e = k.ptr<ListEntry>(e)->Flink) ++s.ThreadCount;
    s.HandleCount = count_handles(k);
    return kStatusSuccess;
}
}  // namespace

uint32_t process(Kernel& k) {
    uint32_t& address = k.state<ProcessBlock>().address;
    if (address) return address;
    address = k.allocate(sizeof(KProcess));
    KProcess& p = *k.ptr<KProcess>(address);
    make_empty(k, address + uint32_t(offsetof(KProcess, ReadyListHead)));
    make_empty(k, address + uint32_t(offsetof(KProcess, ThreadListHead)));
    p.ThreadQuantum = 20 * kQuantumPerMillisecond;
    p.BasePriority = kNormalPriority;
    return address;
}

void add_process(Exports& e) { NUE_XBOX_EXPORT(e, PsQueryStatistics); }

}  // namespace nue::legacy::xbox::system::ps
