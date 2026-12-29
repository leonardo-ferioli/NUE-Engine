// Frames from the console's thread to the mix thread. Neither ever waits for the other: when the ring is full the writer takes the oldest frames away from the reader, and a
// reader that was looking at one of them notices and looks again. A frame is its samples and the rate it was made at, so a new rate comes with the first frame that has it.
#pragma once
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace nue::legacy::host_sound {

class Ring {
public:
    Ring(uint32_t channels, uint32_t frames) : channels_(channels), size_(std::bit_ceil(frames)), cells_(std::make_unique<std::atomic<float>[]>(size_t(size_) * (channels + 1))) {}
    uint32_t size() const { return size_; }

    // The writer. sample(i) gives the i-th sample. When the ring would hold more than `full` frames, the oldest go until `keep` are left, and all of the old ones if that is
    // not enough; of a push longer than `full` its end stays. Returns how many frames were lost. keep <= full <= size()
    template <class Sample> uint64_t write(uint32_t frames, float rate, uint32_t keep, uint32_t full, Sample&& sample) {
        const uint32_t skipped = frames > full ? frames - full : 0;
        frames -= skipped;
        uint64_t lost = skipped;
        const uint64_t at = written_.load(std::memory_order_relaxed);
        uint64_t first = read_.load(std::memory_order_acquire);
        if (at + frames - first > full) {
            const uint64_t begin = std::min(at, at + frames - keep);
            while (first < begin) {
                if (!read_.compare_exchange_weak(first, begin, std::memory_order_acq_rel, std::memory_order_acquire)) continue;
                lost += begin - first;
                break;
            }
        }
        for (uint32_t f = 0; f < frames; ++f) {
            std::atomic<float>* cell = frame(at + f);
            for (uint32_t c = 0; c < channels_; ++c) cell[c].store(sample(size_t(skipped + f) * channels_ + c), std::memory_order_relaxed);
            cell[channels_].store(rate, std::memory_order_relaxed);
        }
        written_.store(at + frames, std::memory_order_release);
        return lost;
    }

    // The reader: the next frame, if there is one.
    struct Read { bool any = false, jumped = false; /* frames were lost before this one */ float rate = 0; };
    Read read(float* samples) {
        uint64_t first = read_.load(std::memory_order_acquire);
        while (first < written_.load(std::memory_order_acquire)) {
            const std::atomic<float>* cell = frame(first);
            for (uint32_t c = 0; c < channels_; ++c) samples[c] = cell[c].load(std::memory_order_relaxed);
            const float rate = cell[channels_].load(std::memory_order_relaxed);
            // Only if nobody has taken it away meanwhile. The writer moves read_ before it writes over a frame, so a frame that is still ours is whole.
            if (!read_.compare_exchange_weak(first, first + 1, std::memory_order_acq_rel, std::memory_order_acquire)) continue;
            const bool jumped = first != expected_;
            expected_ = first + 1;
            return {true, jumped, rate};
        }
        return {};
    }

    // Anybody
    uint32_t waiting() const {
        const uint64_t first = read_.load(std::memory_order_acquire);        // before the other, which is never behind it
        return uint32_t(written_.load(std::memory_order_acquire) - first);
    }
    uint64_t written() const { return written_.load(std::memory_order_acquire); }

private:
    std::atomic<float>* frame(uint64_t index) const { return &cells_[size_t(index & (size_ - 1)) * (channels_ + 1)]; }
    const uint32_t channels_, size_;
    const std::unique_ptr<std::atomic<float>[]> cells_;
    alignas(64) std::atomic<uint64_t> written_{0};          // the writer's alone
    alignas(64) std::atomic<uint64_t> read_{0};             // the reader's, and the writer's when the ring is full
    alignas(64) uint64_t expected_ = 0;                     // the reader's: what comes next if nothing is lost
};

}  // namespace nue::legacy::host_sound
