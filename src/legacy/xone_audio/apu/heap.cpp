#include "apu/heap.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <mutex>

namespace nue::legacy::xone::audio::apu {
namespace {
constexpr uint32_t kGrain = 64;                             // a cache line: two pieces never share one
struct Heap {
    std::mutex mutex;
    std::atomic<uint8_t*> block{nullptr};
    uint32_t end = 0;                                       // of the title's part
    std::map<uint32_t, uint32_t> free, used;                // address -> bytes
};
Heap& heap() { static auto* h = new Heap; return *h; }
}  // namespace

HResult create_heap(uint64_t bytes) {
    Heap& h = heap();
    std::lock_guard lock(h.mutex);
    if (h.block) return hresult_from_win32(183);            // ERROR_ALREADY_EXISTS
    bytes = (bytes + 0xFFFF) & ~uint64_t(0xFFFF);
    if (!bytes || bytes > 0x10000000) return E_InvalidArg;
    auto* p = static_cast<uint8_t*>(::operator new(kFirst + bytes + kPrivate, std::align_val_t(0x10000), std::nothrow));
    if (!p) return E_OutOfMemory;
    std::memset(p, 0, kFirst + bytes + kPrivate);
    h.end = uint32_t(kFirst + bytes);
    h.free = {{kFirst, uint32_t(bytes)}};
    h.used.clear();
    h.block.store(p, std::memory_order_release);
    return S_Ok;
}

void destroy_heap() {
    Heap& h = heap();
    std::lock_guard lock(h.mutex);
    if (uint8_t* p = h.block.exchange(nullptr)) ::operator delete(p, std::align_val_t(0x10000));
    h.end = 0;
    h.free.clear();
    h.used.clear();
}

void* allocate(uint32_t bytes, uint32_t alignment) {
    if (!bytes || bytes > 0x10000000 || (alignment && !std::has_single_bit(alignment)) || alignment > 0x10000) return nullptr;
    alignment = std::max(alignment, kGrain);
    bytes = (bytes + kGrain - 1) & ~(kGrain - 1);
    Heap& h = heap();
    std::lock_guard lock(h.mutex);
    uint8_t* block = h.block;
    for (auto i = h.free.begin(); i != h.free.end(); ++i) {
        const uint32_t from = i->first, room = i->second, at = (from + alignment - 1) & ~(alignment - 1);
        if (at - from > room || room - (at - from) < bytes) continue;
        h.free.erase(i);
        if (at != from) h.free[from] = at - from;
        if (const uint32_t left = room - (at - from) - bytes) h.free[at + bytes] = left;
        h.used[at] = bytes;
        std::memset(block + at, 0, bytes);
        return block + at;
    }
    return nullptr;
}

void release(void* p) {
    const uint32_t at = to_apu(p);
    Heap& h = heap();
    std::lock_guard lock(h.mutex);
    const auto i = h.used.find(at);
    if (i == h.used.end()) return;
    auto [next, fresh] = h.free.emplace(at, i->second);
    h.used.erase(i);
    if (const auto after = std::next(next); after != h.free.end() && next->first + next->second == after->first) { next->second += after->second; h.free.erase(after); }
    if (next != h.free.begin()) if (const auto before = std::prev(next); before->first + before->second == next->first) { before->second += next->second; h.free.erase(next); }
}

uint8_t* base() { return heap().block.load(std::memory_order_acquire); }
uint32_t private_part() { return heap().end; }
uint32_t block_bytes() { return heap().end + kPrivate; }
uint32_t to_apu(const void* p) {
    const uint8_t* b = base();
    const uint64_t distance = uint64_t(p) - uint64_t(b);
    return b && distance >= kFirst && distance < heap().end ? uint32_t(distance) : 0;
}
uint8_t* from_apu(uint32_t address, uint64_t bytes) {
    uint8_t* b = base();
    return b && address >= kFirst && address + bytes <= heap().end ? b + address : nullptr;
}

}  // namespace nue::legacy::xone::audio::apu
