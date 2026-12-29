// system/memory: direct and flexible memory, mmap, queries, pools. Package ps4-kernel-memory. The functions are in functions.hpp and the files it names; here are the tables that
// images are linked against, one per library of libkernel that has any of them.
#include "memory/functions.hpp"
#include "memory/books.hpp"
#include "memory/memory.hpp"
#include "module.hpp"

#include <iterator>

namespace nue::legacy::ps4::system {
namespace memory {
namespace {

const Export kKernel[] = {
    // direct memory
    NUE_PS4_EXPORT(sceKernelGetDirectMemorySize), NUE_PS4_EXPORT(sceKernelAllocateDirectMemory), NUE_PS4_EXPORT(sceKernelAllocateMainDirectMemory),
    NUE_PS4_EXPORT(sceKernelReleaseDirectMemory), NUE_PS4_EXPORT(sceKernelCheckedReleaseDirectMemory), NUE_PS4_EXPORT(sceKernelAvailableDirectMemorySize),
    NUE_PS4_EXPORT(sceKernelDirectMemoryQuery), NUE_PS4_EXPORT(sceKernelGetDirectMemoryType), NUE_PS4_EXPORT(sceKernelSetDirectMemoryType),
    NUE_PS4_EXPORT_NOTE(sceKernelMapDirectMemory, "a second mapping of the same memory works without sceKernelEnableDmemAliasing, and not at all where the host cannot do it"),
    NUE_PS4_EXPORT_NOTE(sceKernelMapNamedDirectMemory, "like sceKernelMapDirectMemory"), NUE_PS4_EXPORT_NOTE(sceKernelMapDirectMemory2, "like sceKernelMapDirectMemory"),
    NUE_PS4_EXPORT_NOTE(sceKernelInternalMapDirectMemory, "all pools are the title's"), NUE_PS4_EXPORT_NOTE(sceKernelInternalMapNamedDirectMemory, "all pools are the title's"),
    NUE_PS4_ACCEPTED(sceKernelEnableDmemAliasing, "always on where the host can show memory twice"), NUE_PS4_ACCEPTED(sceKernelEnableDmemAliasing2, "always on where the host can show memory twice"),
    // flexible memory, address space
    NUE_PS4_EXPORT(sceKernelMapFlexibleMemory), NUE_PS4_EXPORT(sceKernelMapNamedFlexibleMemory),
    NUE_PS4_EXPORT_NOTE(sceKernelMapNamedSystemFlexibleMemory, "not counted in the title's budget, and without a limit of its own"),
    NUE_PS4_EXPORT(sceKernelReleaseFlexibleMemory), NUE_PS4_EXPORT_NOTE(sceKernelAvailableFlexibleMemorySize, "images and the stacks that the layer makes are not counted"),
    NUE_PS4_EXPORT(sceKernelConfiguredFlexibleMemorySize), NUE_PS4_EXPORT(sceKernelReserveVirtualRange), NUE_PS4_EXPORT(sceKernelSetPrtAperture), NUE_PS4_EXPORT(sceKernelGetPrtAperture),
    // questions, names
    NUE_PS4_EXPORT(sceKernelVirtualQuery), NUE_PS4_EXPORT(sceKernelQueryMemoryProtection), NUE_PS4_EXPORT(sceKernelIsStack), NUE_PS4_EXPORT(sceKernelSetVirtualRangeName),
    NUE_PS4_EXPORT(sceKernelClearVirtualRangeName), NUE_PS4_EXPORT_NOTE(sceKernelGetPageTableStats, "counted from the title's mappings, out of 8192"),
    // the kernel's calls
    NUE_PS4_EXPORT(sceKernelMmap), NUE_PS4_EXPORT(sceKernelMunmap), NUE_PS4_EXPORT(sceKernelMprotect), NUE_PS4_EXPORT(sceKernelMtypeprotect), NUE_PS4_EXPORT(sceKernelMsync),
    NUE_PS4_EXPORT(sceKernelMlock), NUE_PS4_EXPORT(sceKernelMunlock), NUE_PS4_ACCEPTED(sceKernelMlockall, "memory always stays"), NUE_PS4_ACCEPTED(sceKernelMunlockall, "memory always stays"),
    NUE_PS4_EXPORT_NOTE(mmap, "a view of a file is a copy, written back by msync and munmap"), NUE_PS4_EXPORT(munmap), NUE_PS4_EXPORT(mprotect), NUE_PS4_EXPORT(msync), NUE_PS4_EXPORT(mlock),
    NUE_PS4_EXPORT(munlock), NUE_PS4_ACCEPTED(mlockall, "memory always stays"), NUE_PS4_ACCEPTED(munlockall, "memory always stays"), NUE_PS4_ACCEPTED(madvise, "advice"),
    NUE_PS4_EXPORT(getpagesize),
    // several at once
    NUE_PS4_EXPORT(sceKernelBatchMap), NUE_PS4_EXPORT(sceKernelBatchMap2),
    // pools
    NUE_PS4_EXPORT(sceKernelMemoryPoolExpand), NUE_PS4_EXPORT(sceKernelMemoryPoolReserve), NUE_PS4_EXPORT(sceKernelMemoryPoolCommit), NUE_PS4_EXPORT(sceKernelMemoryPoolDecommit),
    NUE_PS4_EXPORT_NOTE(sceKernelMemoryPoolMove, "the order of its arguments is that of the batch entry; nobody has written it down"), NUE_PS4_EXPORT(sceKernelMemoryPoolBatch),
    NUE_PS4_EXPORT(sceKernelMemoryPoolGetBlockStats),
    // what the system and its tools have for themselves: named, so that a title that asks for one says which
    NUE_PS4_MISSING("mincore"), NUE_PS4_MISSING("sceKernelVirtualQueryAll"), NUE_PS4_MISSING("sceKernelClearGameDirectMemory"), NUE_PS4_MISSING("sceKernelProtectDirectMemory"),
    NUE_PS4_MISSING("sceKernelAllocateDirectMemoryForMiniApp"), NUE_PS4_MISSING("sceKernelSuspendDirectMemoryRelease"), NUE_PS4_MISSING("sceKernelResumeDirectMemoryRelease"),
    NUE_PS4_MISSING("sceKernelMapSanitizerShadowMemory"), NUE_PS4_MISSING("sceKernelAllocateTraceDirectMemory"), NUE_PS4_MISSING("sceKernelMapTraceMemory"),
};
const Export kPosix[] = {
    NUE_PS4_EXPORT_NOTE(mmap, "a view of a file is a copy, written back by msync and munmap"), NUE_PS4_EXPORT(munmap), NUE_PS4_EXPORT(mprotect), NUE_PS4_EXPORT(msync), NUE_PS4_EXPORT(mlock),
    NUE_PS4_EXPORT(munlock), NUE_PS4_ACCEPTED(mlockall, "memory always stays"), NUE_PS4_ACCEPTED(munlockall, "memory always stays"), NUE_PS4_ACCEPTED(madvise, "advice"),
    NUE_PS4_EXPORT(getpagesize),
};
// Small libraries of the same module, with one or two of these names each.
const Export kAliasing[] = {NUE_PS4_ACCEPTED(sceKernelEnableDmemAliasing, "always on where the host can show memory twice")};
const Export kAvailable[] = {NUE_PS4_EXPORT_NOTE(sceKernelAvailableFlexibleMemorySize, "images and the stacks that the layer makes are not counted")};
const Export kMmap[] = {NUE_PS4_EXPORT(mmap), NUE_PS4_EXPORT(sceKernelMmap)};
const Export kBefore250[] = {
    NUE_PS4_EXPORT_AS("sceKernelMapDirectMemory", pre250_sceKernelMapDirectMemory, Done, "as it was before 2.50"),
    NUE_PS4_EXPORT_AS("sceKernelMapNamedDirectMemory", pre250_sceKernelMapNamedDirectMemory, Done, "as it was before 2.50"), NUE_PS4_EXPORT(sceKernelBatchMap),
};

template <size_t N> void add(const char* library, const Export (&table)[N]) { add_library(library, "libkernel", table, N); }

}  // namespace
}  // namespace memory

void add_memory(Services&) {
    using namespace memory;
    if (system_configuration().neo) window();                           // it has more memory than the bridge would make a window for by itself, and the images come next
    add("libkernel", kKernel);
    add("libkernel_unity", kKernel);
    add("libScePosix", kPosix);
    for (const char* library : {"libkernel_dmem_aliasing", "libkernel_dmem_aliasing2", "libkernel_dmem_aliasing2_for_dev", "libkernel_dmem_aliasing3"}) add(library, kAliasing);
    add("libkernel_avlfmem", kAvailable);
    add("libkernel_mmap", kMmap);
    add("libkernel_pre250mmap", kBefore250);
}

}  // namespace nue::legacy::ps4::system
