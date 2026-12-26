// Queries, fences, caches and what else the console leaves to the title.
#include "xone/context.hpp"
#include "xone/names.hpp"
#include "xone/session.hpp"

namespace nue::d3d11x::xone {

void ContextObject::Begin(Query* q) { const auto l = work(); to_->begin_query(handle(q)); }
void ContextObject::End(Query* q) { const auto l = work(); to_->end_query(handle(q)); }
HResult ContextObject::GetData(Query* q, void* data, uint32_t size, uint32_t) {
    if (!q || recorder_) return abi::E_InvalidArg;
    std::array<std::byte, 128> result{};
    const auto l = work();
    if (!live().device.query_result(q->handle(), {result.data(), std::min<size_t>(result.size(), q->GetDataSize())})) return abi::S_False;
    if (data) std::memcpy(data, result.data(), std::min<size_t>(size, result.size()));
    return abi::S_Ok;
}

// The renderer orders its own work. What these say here is that the CPU may have written to memory where resources were placed.
void ContextObject::FlushGpuCaches(Resource*) { live().gpu.memory_changed(); to_->hint(Hint::FlushCaches, 0); }
// The flags are the bits of the chip's CP_COHER_CNTL register. The first texture cache alone (bit 22) is what a title empties between a compute shader and what reads
// its results, many times in a picture: the second one, which would still have a texture's old bytes, stays.
void ContextObject::FlushGpuCacheRange(uint32_t flags, void* where, uint64_t bytes) {
    constexpr uint32_t kFirstTextureCache = 1u << 22;
    auto& gpu = live().gpu;
    if (flags == kFirstTextureCache) gpu.buffers_changed();
    else if (where && bytes) gpu.memory_changed(where, bytes);
    else gpu.memory_changed();
    to_->hint(Hint::FlushCacheRange, flags);
}

uint64_t ContextObject::InsertFence(uint32_t) {
    if (recorder_) { not_done("InsertFence on a deferred context"); return 0; }
    const auto l = work();
    return live().device.insert_fence();
}
void ContextObject::WriteAtEndOfPipe(void* where, uint32_t value) { const auto l = work(); to_->write_when_done(where, value, 4); }

// Code of the headers that writes commands itself asks here when it has no room. Nothing reads what it writes.
void* ContextObject::CommandRoom() {
    at<void*>(0x50) = room_.get();
    at<void*>(0x58) = room_.get() + 2048;                               // a command that begins before the end may pass it
    return room_.get();
}

}  // namespace nue::d3d11x::xone
