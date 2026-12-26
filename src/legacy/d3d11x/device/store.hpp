// A number written where the game looks at it from another thread.
#pragma once
#include <atomic>
#include <cstdint>

namespace nue::d3d11x {

template <class T> void store_release(void* where, T value) {
#if defined(__clang__) || defined(__GNUC__)
    __atomic_store_n(static_cast<T*>(where), value, __ATOMIC_RELEASE);   // the NDK's library has no std::atomic_ref
#else
    std::atomic_ref<T>(*static_cast<T*>(where)).store(value, std::memory_order_release);
#endif
}
inline void store_release(void* where, uint64_t value, uint32_t bytes) { if (bytes == 4) store_release<uint32_t>(where, uint32_t(value)); else store_release<uint64_t>(where, value); }

}  // namespace nue::d3d11x
