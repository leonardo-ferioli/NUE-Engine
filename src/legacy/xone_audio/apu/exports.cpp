// The functions that titles use for that memory. They come from acphal.dll.
#include "acp/parts.hpp"
#include "apu/heap.hpp"

#include "nue_legacy/xone/library.hpp"

#include <bit>
#include <iterator>

namespace nue::legacy::xone::audio {
namespace {
// The console keeps two pools, with and without the processors' caches. Here every memory is coherent: they are one.
HResult ApuCreateHeap(uint32_t first, uint32_t second) { return apu::create_heap(uint64_t(first) + second); }
HResult ApuAlloc(void** out, uint32_t* address, uint32_t bytes, uint32_t alignment, uint32_t) {
    if (!out) return E_Pointer;
    if (!bytes || (alignment && !std::has_single_bit(alignment))) return E_InvalidArg;
    *out = apu::allocate(bytes, alignment);
    if (!*out) return E_OutOfMemory;
    if (address) *address = apu::to_apu(*out);
    return S_Ok;
}
void ApuFree(void* p) { if (p) apu::release(p); }
uint32_t ApuMapVirtualAddress(const void* p) { return apu::to_apu(p); }
void* ApuMapApuAddress(uint32_t address) { return apu::from_apu(address, 1); }
uint8_t ApuIsVirtualAddressValid(const void* p, uint32_t alignment) { const uint32_t a = apu::to_apu(p); return a && (alignment < 2 || a % alignment == 0); }

const Export kExports[] = {
    NUE_XONE_EXPORT("acphal.dll", ApuCreateHeap),
    NUE_XONE_EXPORT("acphal.dll", ApuAlloc),
    NUE_XONE_EXPORT("acphal.dll", ApuFree),
    NUE_XONE_EXPORT("acphal.dll", ApuMapVirtualAddress),
    NUE_XONE_EXPORT("acphal.dll", ApuMapApuAddress),
    NUE_XONE_EXPORT("acphal.dll", ApuIsVirtualAddressValid),
};
}  // namespace

void add_audio_memory() { add_library("acphal.dll", kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::audio
