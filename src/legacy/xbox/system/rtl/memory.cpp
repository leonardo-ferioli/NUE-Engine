// Bytes and words in memory.
#include "rtl/rtl.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::rtl {
namespace {

// How many bytes are equal before the first that is not.
uint32_t RtlCompareMemory(X86Context& ctx, uint32_t first, uint32_t second, uint32_t bytes) {
    Kernel& k = Kernel::of(ctx);
    const uint8_t *a = k.ptr<uint8_t>(first), *b = k.ptr<uint8_t>(second);
    return uint32_t(std::mismatch(a, a + bytes, b).first - a);
}
// The same against a word that repeats. Whole words only: what is over of `bytes` is left out.
uint32_t RtlCompareMemoryUlong(X86Context& ctx, uint32_t memory, uint32_t bytes, uint32_t pattern) {
    const uint32_t* const words = Kernel::of(ctx).ptr<uint32_t>(memory);
    uint32_t n = 0;
    while (n < bytes / 4 && words[n] == pattern) ++n;
    return n * 4;
}
void RtlFillMemory(X86Context& ctx, uint32_t memory, uint32_t bytes, uint8_t value) { std::memset(Kernel::of(ctx).ptr<uint8_t>(memory), value, bytes); }
void RtlZeroMemory(X86Context& ctx, uint32_t memory, uint32_t bytes) { RtlFillMemory(ctx, memory, bytes, 0); }
void RtlFillMemoryUlong(X86Context& ctx, uint32_t memory, uint32_t bytes, uint32_t pattern) {
    uint32_t* const words = Kernel::of(ctx).ptr<uint32_t>(memory);
    std::fill(words, words + bytes / 4, pattern);
}
void RtlMoveMemory(X86Context& ctx, uint32_t destination, uint32_t source, uint32_t bytes) {
    Kernel& k = Kernel::of(ctx);
    std::memmove(k.ptr<uint8_t>(destination), k.ptr<uint8_t>(source), bytes);
}
}  // namespace

void add_memory(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlCompareMemory);
    NUE_XBOX_EXPORT(e, RtlCompareMemoryUlong);
    NUE_XBOX_EXPORT(e, RtlFillMemory);
    NUE_XBOX_EXPORT(e, RtlZeroMemory);
    NUE_XBOX_EXPORT(e, RtlFillMemoryUlong);
    NUE_XBOX_EXPORT(e, RtlMoveMemory);
}

}  // namespace nue::legacy::xbox::system::rtl
