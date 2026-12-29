// The registers of one block, as 32-bit words that the processor's thread and the FIFO's thread may both touch at any time.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>

namespace nue::legacy::xbox::gfx {

class Registers {
public:
    explicit Registers(uint32_t bytes) : mask_(bytes - 1), words_(new std::atomic<uint32_t>[bytes / 4]) { clear(); }          // a power of two

    uint32_t get(uint32_t offset) const { return word(offset).load(std::memory_order_acquire); }
    void set(uint32_t offset, uint32_t value) { word(offset).store(value, std::memory_order_release); }
    uint32_t raise(uint32_t offset, uint32_t bits) { return word(offset).fetch_or(bits, std::memory_order_acq_rel); }
    uint32_t drop(uint32_t offset, uint32_t bits) { return word(offset).fetch_and(~bits, std::memory_order_acq_rel); }
    // The bits of `mask` become those of `value`; the others stay, whatever the other thread does to them meanwhile.
    void set_bits(uint32_t offset, uint32_t mask, uint32_t value) {
        uint32_t old = get(offset);
        while (!word(offset).compare_exchange_weak(old, (old & ~mask) | (value & mask), std::memory_order_acq_rel)) {}
    }
    void clear() { for (uint32_t n = 0; n <= mask_ / 4; ++n) words_[n].store(0, std::memory_order_relaxed); }

private:
    std::atomic<uint32_t>& word(uint32_t offset) const { return words_[(offset & mask_) / 4]; }
    uint32_t mask_;
    std::unique_ptr<std::atomic<uint32_t>[]> words_;
};

}  // namespace nue::legacy::xbox::gfx
