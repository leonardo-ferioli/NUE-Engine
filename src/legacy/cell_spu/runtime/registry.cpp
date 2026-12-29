// Which recompiled image lies at an address: the bytes decide, since programs load one code over another.
//
// An image with a fixed address is compared at that address. For a relocatable one every quadword below pc may be its beginning: the hash of each is looked up among the beginnings
// that are registered, and what is found there is compared as a whole. So a place where nothing begins costs one short hash, however many images there are.
#include "runtime/registry.hpp"
#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <mutex>

namespace nue::legacy::cell_spu {
namespace {
constexpr uint32_t kMostFunctions = 0xFFFF;                             // a number of 16 bits, and 0 is none

uint32_t offset_of(const SPUImage& image, uint32_t address) { return image.relocatable ? address : address - image.address; }

const char* what_is_wrong(const SPUImage& image) {
    if (image.version != kSpuCodeVersion) return "another version of nue_spu_recomp made it";
    if (!image.size || image.size > kLocalStore) return "its code has no size, or one that no local store has";
    if (!image.relocatable && (image.address % 4 || image.address > kLocalStore - image.size)) return "its code does not lie in a local store";
    if (image.function_count > kMostFunctions || (image.function_count && !image.functions)) return "its functions are not there, or too many";
    for (uint32_t n = 0; n < image.function_count; ++n) {
        const uint32_t at = offset_of(image, image.functions[n].address);
        if (at >= image.size || at % 4) return "one of its functions is outside of its code";
    }
    if (image.bytes && code_hash({image.bytes, image.size}) != image.hash) return "its hash is not that of its bytes";
    return nullptr;
}
}  // namespace

KnownImage::KnownImage(const SPUImage& image) : image_(&image), functions_((image.size + 3) / 4) {
    if (image.size >= kStart) start_ = image.bytes ? code_hash({image.bytes, kStart}) : image.start;
    for (uint32_t n = 0; n < image.function_count; ++n) {
        uint16_t& place = functions_[offset_of(image, image.functions[n].address) / 4];
        if (!place && image.functions[n].host) place = uint16_t(n + 1);
    }
}

bool KnownImage::same(const uint8_t* there) const {
    if (image_->bytes) return std::memcmp(there, image_->bytes, image_->size) == 0;
    if (start_ && code_hash({there, kStart}) != start_) return false;
    return code_hash({there, image_->size}) == image_->hash;
}

void Registry::add(const SPUImage& image) {
    if (const char* wrong = what_is_wrong(image)) {
        NUE_LOGE("cell_spu", "the recompiled image \"%s\" is not used: %s", image.name ? image.name : "", wrong);
        return;
    }
    const std::unique_lock lock(mutex_);
    for (const auto& known : all_) if (&known->image() == &image) return;
    all_.push_back(std::make_unique<KnownImage>(image));
    const KnownImage* const added = all_.back().get();
    if (!image.relocatable) {
        fixed_.insert(std::upper_bound(fixed_.begin(), fixed_.end(), added, [](const KnownImage* a, const KnownImage* b) { return a->size() > b->size(); }), added);
    } else if (const uint64_t start = added->start()) {
        moving_[start].push_back(added);
        starts_[start / 64 % 64] |= 1ull << start % 64;
        longest_ = std::max(longest_, image.size);
    } else {
        unmarked_.push_back(added);
    }
    count_.fetch_add(1, std::memory_order_release);
}

Place Registry::find(const uint8_t* ls, uint32_t pc) const {
    pc &= kCodeMask;
    const std::shared_lock lock(mutex_);
    Place first;
    for (const KnownImage* image : fixed_) {
        const Place here{image, image->image().address};
        if (!here.covers(pc) || (first && !here.function(pc)) || !here.lies_in(ls)) continue;
        if (here.function(pc)) return here;
        first = here;
    }
    return first ? first : find_moving(ls, pc);
}

Place Registry::find_moving(const uint8_t* ls, uint32_t pc) const {
    Place first;
    const auto good = [&](const KnownImage* image, uint32_t start) {    // true: no other one can be better
        const Place here{image, start};
        if (!here.covers(pc) || start > kLocalStore - image->size() || (first && !here.function(pc)) || !here.lies_in(ls)) return false;
        first = here;
        return here.function(pc) != nullptr;
    };
    const int32_t lowest = longest_ > pc ? 0 : int32_t(pc - longest_ + 1);                      // a code that begins lower ends before pc
    for (int32_t at = int32_t(pc & kQuadMask); at >= lowest; at -= int32_t(kStart)) {
        const uint32_t start = uint32_t(at);
        const uint64_t mark = code_hash({ls + start, kStart});
        if (!(starts_[mark / 64 % 64] >> mark % 64 & 1)) continue;
        const auto beginning = moving_.find(mark);
        if (beginning == moving_.end()) continue;
        for (const KnownImage* image : beginning->second) if (good(image, start)) return first;
    }
    for (const KnownImage* image : unmarked_) {                         // only where pc would be a function of it, or each place would cost a hash of the whole code
        const SPUImage& i = image->image();
        for (uint32_t n = 0; n < i.function_count; ++n) {
            const uint32_t at = i.functions[n].address;
            if (at <= pc && (pc - at) % kStart == 0 && good(image, pc - at)) return first;
        }
    }
    return first;
}

// Never destroyed: threads of the guest may still be looking for an image while the process ends.
Registry& registry() {
    static Registry& all = *new Registry;
    return all;
}

void add_image(const SPUImage& image) { registry().add(image); }

const SPUImage* find_image(const uint8_t* ls, uint32_t pc, uint32_t* base) {
    const Place found = registry().find(ls, pc);
    if (base) *base = found.base();
    return found ? &found.image->image() : nullptr;
}

}  // namespace nue::legacy::cell_spu
