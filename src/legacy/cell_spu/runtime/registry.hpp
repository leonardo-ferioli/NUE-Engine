// The recompiled images of the process, and the question which of them lies in a local store.
#pragma once
#include "nue_legacy/cell_spu/runtime.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace nue::legacy::cell_spu {

// The beginning of a code by which it is looked for, and the step between the places where a relocatable one may lie: a quadword, as a DMA transfer brings it.
inline constexpr uint32_t kStart = 16;

// A registered image, with what has to be worked out only once.
class KnownImage {
public:
    explicit KnownImage(const SPUImage& image);

    const SPUImage& image() const { return *image_; }
    uint32_t size() const { return image_->size; }
    uint64_t start() const { return start_; }                           // code_hash() of its first quadword, 0: not known
    SPUFunc* at(uint32_t offset) const {                                // offset < size(). null: no function begins there
        const uint16_t n = functions_[offset / 4];
        return n ? image_->functions[n - 1].host : nullptr;
    }
    bool same(const uint8_t* there) const;                              // its code is there: size() bytes that can be read
    bool first_time() const { return !seen_.load(std::memory_order_relaxed) && !seen_.exchange(true); }        // once true: for the trace

private:
    const SPUImage* image_;
    uint64_t start_ = 0;
    std::vector<uint16_t> functions_;                                   // for each word: the number of its function in the image, from 1
    mutable std::atomic<bool> seen_{false};
};

// An image where it lies.
struct Place {
    const KnownImage* image = nullptr;
    uint32_t start = 0;                                                 // the address of its first byte

    explicit operator bool() const { return image; }
    uint32_t base() const { return image && image->image().relocatable ? start : 0; }           // what ctx.base is meanwhile
    bool covers(uint32_t pc) const { return image && pc - start < image->size(); }
    SPUFunc* function(uint32_t pc) const { return covers(pc) ? image->at(pc - start) : nullptr; }
    bool lies_in(const uint8_t* ls) const { return image->same(ls + start); }
};

class Registry {
public:
    void add(const SPUImage& image);
    Place find(const uint8_t* ls, uint32_t pc) const;                   // see find_image()
    uint32_t count() const { return count_.load(std::memory_order_acquire); }                   // moves when one is added

private:
    Place find_moving(const uint8_t* ls, uint32_t pc) const;

    mutable std::shared_mutex mutex_;
    std::vector<std::unique_ptr<KnownImage>> all_;
    std::vector<const KnownImage*> fixed_;                              // the longest first
    std::unordered_map<uint64_t, std::vector<const KnownImage*>> moving_;                       // the relocatable ones, by start()
    std::array<uint64_t, 64> starts_{};                                 // a bit for each start() in moving_: most places of a local store need nothing else
    uint32_t longest_ = 0;                                              // of moving_
    std::vector<const KnownImage*> unmarked_;                           // relocatable, and nobody said how they begin
    std::atomic<uint32_t> count_{0};
};
Registry& registry();

}  // namespace nue::legacy::cell_spu
