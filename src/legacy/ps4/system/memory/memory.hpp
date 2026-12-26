// What a range of the title's memory is, for the parts of the system layer that make memory which is not sceKernelMap*'s: stacks, images, save data mounts. The books are
// kept by memory/ (package ps4-kernel-memory), over the window of the bridge (nue_legacy/ps4/bridge/memory.hpp).
#pragma once
#include <cstdint>
#include <string>

namespace nue::legacy::ps4::system {

enum class RangeKind : uint8_t { Free, Reserved, Direct, Flexible, Stack, Image, Pool };
struct RangeInfo {
    uint64_t address = 0, bytes = 0;
    RangeKind kind = RangeKind::Free;
    uint32_t protection = 0;             // ps4::Protection
    int32_t memory_type = 0;             // direct memory: 0 write-back, 3 write-combining, 10 write-back for the GPU
    uint64_t physical = 0;               // Direct: offset in the console's direct memory
    std::string name;                    // sceKernelMapNamed..., sceKernelSetVirtualRangeName
};
// Tells the books of memory that another part or the bridge has taken from the window, so that sceKernelVirtualQuery finds it.
void note_range(uint64_t address, uint64_t bytes, RangeKind kind, uint32_t protection, const char* name);
void forget_range(uint64_t address, uint64_t bytes);
bool find_range(uint64_t address, bool or_next, RangeInfo& out);         // or_next: the first range after it, when there is none at it

}  // namespace nue::legacy::ps4::system
