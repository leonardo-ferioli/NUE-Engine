// MmGlobalData and ObpObjectHandleTable are the kernel's own tables, exported for its debugger. The pages here are counted by the bridge and the handles by Objects, so what the
// structures point at is mostly empty; but it is there, and the number of free pages is the true one.
#include "ex/ex.hpp"

#include "nue_legacy/xbox/kernel_types.hpp"

namespace nue::legacy::xbox::system::ex {
namespace {
constexpr uint32_t kGlobalData = 102, kHandleTable = 245;

struct MmGlobalData { uint32_t RetailPfnRegion, SystemPteRange, AvailablePages, AllocatedPagesByUsage, AddressSpaceLock, VadRoot, VadHint, VadFreeHint; };      // all pointers
struct ObjectHandleTable { int32_t HandleCount; uint32_t FirstFreeTableEntry, NextHandleNeedingPool, RootTable, BuiltinRootTable[8]; };
static_assert(sizeof(MmGlobalData) == 32 && sizeof(ObjectHandleTable) == 48);
constexpr uint32_t kTableBytes = 256;                               // for whatever a pointer above names; none is longer
}  // namespace

void add_internals(Kernel& k) {
    MmGlobalData& g = *k.ptr<MmGlobalData>(k.add_variable(kGlobalData, sizeof(MmGlobalData)));
    for (uint32_t* p : {&g.RetailPfnRegion, &g.SystemPteRange, &g.AvailablePages, &g.AllocatedPagesByUsage, &g.AddressSpaceLock, &g.VadRoot, &g.VadHint, &g.VadFreeHint})
        *p = k.allocate(kTableBytes);
    RtlCriticalSection& lock = *k.ptr<RtlCriticalSection>(g.AddressSpaceLock);
    lock.Event = {kSynchronizationEvent, 0, sizeof(KEvent) / 4, 0, 0, {g.AddressSpaceLock + 8, g.AddressSpaceLock + 8}};
    lock.LockCount = -1;                                            // free

    const uint32_t table = k.add_variable(kHandleTable, sizeof(ObjectHandleTable));
    k.ptr<ObjectHandleTable>(table)->RootTable = table + uint32_t(offsetof(ObjectHandleTable, BuiltinRootTable));
}
void refresh_internals(Kernel& k) { *k.ptr<uint32_t>(k.variable<MmGlobalData>(kGlobalData)->AvailablePages) = k.memory().free_pages(); }

}  // namespace nue::legacy::xbox::system::ex
