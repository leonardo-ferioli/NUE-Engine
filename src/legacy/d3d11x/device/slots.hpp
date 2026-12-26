// What a renderer keeps for each id.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <utility>

namespace nue::d3d11x {

template <class T> class Slots {   // id -> object. Reading takes no lock: chunks never move.
public:
    ~Slots() { for (auto& c : chunks_) delete[] c.load(); }
    T* get(uint32_t id) const {
        T* c = id / kChunk < kChunks ? chunks_[id / kChunk].load(std::memory_order_acquire) : nullptr;
        return c ? c + id % kChunk : nullptr;
    }
    T* put(uint32_t id, T value) {
        if (id / kChunk >= kChunks) return nullptr;
        std::lock_guard lock(mutex_);
        auto& c = chunks_[id / kChunk];
        if (!c.load()) c.store(new T[kChunk](), std::memory_order_release);
        T* t = c.load() + id % kChunk;
        *t = std::move(value);
        return t;
    }
    template <class F> void each(F&& f) { for (auto& c : chunks_) if (T* t = c.load()) for (uint32_t i = 0; i < kChunk; ++i) f(t[i]); }
private:
    static constexpr uint32_t kChunk = 256, kChunks = 4096;
    std::array<std::atomic<T*>, kChunks> chunks_{};
    std::mutex mutex_;
};

}  // namespace nue::d3d11x
