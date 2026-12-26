#include "acp/contexts.hpp"

#include "nue/core.h"

#include <mutex>

namespace nue::legacy::xone::audio::acp {
namespace {
constexpr uint32_t kBytes[kKinds] = {sizeof(SrcContext), 64, 64, sizeof(DmaContext), sizeof(XmaContext), 64};
constexpr uint32_t kMost = 4096;                            // the lists have 12 bits for the number
constexpr std::align_val_t kAlign{4096};
std::mutex g_mutex;
void* g_array[kKinds];
std::atomic<uint32_t> g_count[kKinds];

void drop() { for (uint32_t k = 0; k < kKinds; ++k) { g_count[k] = 0; if (g_array[k]) ::operator delete(g_array[k], kAlign); g_array[k] = nullptr; } }
template <class T> T* at(Kind k, uint32_t i) { return i < g_count[k].load(std::memory_order_acquire) ? static_cast<T*>(g_array[k]) + i : nullptr; }
}  // namespace

HResult allocate_contexts(Allocation& a) {
    std::lock_guard lock(g_mutex);
    for (uint32_t k = 0; k < kKinds; ++k) if (a.count[k] > kMost) return E_InvalidArg;
    for (uint32_t k = 0; k < kKinds; ++k) if (g_array[k]) return hresult_from_win32(183);                  // ERROR_ALREADY_EXISTS
    for (uint32_t k = 0; k < kKinds; ++k) {
        a.array[k] = nullptr;
        if (!a.count[k]) continue;
        const size_t bytes = size_t(a.count[k]) * kBytes[k];
        if (!(g_array[k] = ::operator new(bytes, kAlign, std::nothrow))) { drop(); return E_OutOfMemory; }
        std::memset(g_array[k], 0, bytes);
        a.array[k] = g_array[k];
        g_count[k].store(a.count[k], std::memory_order_release);
        if (k == kUnknown1 || k == kUnknown2 || k == kUnknown5) NUE_LOGW("xone", "audio processor: %u contexts of kind %u: nothing uses them yet", a.count[k], k);
    }
    return S_Ok;
}
void release_contexts() { std::lock_guard lock(g_mutex); drop(); }

SrcContext* src(uint32_t i) { return at<SrcContext>(kSrc, i); }
DmaContext* dma(uint32_t i) { return at<DmaContext>(kDma, i); }
XmaContext* xma(uint32_t i) { return at<XmaContext>(kXma, i); }

void change(uint32_t& word, uint32_t mask, uint32_t value) {
    std::atomic_ref<uint32_t> w(word);
    uint32_t old = w.load(std::memory_order_relaxed);
    while (!w.compare_exchange_weak(old, (old & ~mask) | (value & mask), std::memory_order_acq_rel, std::memory_order_relaxed)) {}
}

}  // namespace nue::legacy::xone::audio::acp
