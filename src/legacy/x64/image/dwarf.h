// Numbers and addresses as the unwind data of ELF images has them: 7 bits in each byte, or an address in a form that one byte describes. An address is given
// back as an RVA (image.h).
#pragma once
#include "image.h"

#include <algorithm>

namespace nue::x64recomp {

// The byte that describes an address: the form of the number, what it counts from, and whether the address stands where it points to.
enum PointerForm : uint8_t {
    kWord = 0x00, kUleb = 0x01, kUdata2 = 0x02, kUdata4 = 0x03, kUdata8 = 0x04, kSleb = 0x09, kSdata2 = 0x0A, kSdata4 = 0x0B, kSdata8 = 0x0C,
    kFormMask = 0x0F,
    kFromPlace = 0x10, kFromHeader = 0x30, kAligned = 0x50, kFromMask = 0x70,             // none of them: an address of the file
    kIndirect = 0x80,
    kOmitted = 0xFF,
};

// The address in the 8 bytes at `slot`: what a relocation puts there, else what the file has, which holds for an image at the address it was linked for.
// kNone: a null pointer.
inline uint64_t address_in(const Image& image, uint64_t slot) {
    const auto it = std::lower_bound(image.pointers.begin(), image.pointers.end(), slot, [](const PointerSlot& p, uint64_t v) { return p.slot < v; });
    if (it != image.pointers.end() && it->slot == slot) return it->target;
    uint64_t word = 0;
    return image.read(slot, word) && word ? word - image.preferred_base : kNone;
}

// Reads forward from `at`, never beyond `end` or the image. Once something does not fit every answer is 0 (an address: kNone) and good() is false, so whoever
// reads several things asks once, before using them.
class DwarfReader {
public:
    DwarfReader(const Image& image, uint64_t at, uint64_t end)
        : image_(image), at_(at), end_(std::min<uint64_t>(end, image.memory.size())), good_(at <= end_) {}

    bool good() const { return good_; }
    uint64_t at() const { return at_; }
    uint64_t left() const { return good_ ? end_ - at_ : 0; }

    template <class T> T number() {
        T v{};
        if (left() < sizeof v) { good_ = false; return T{}; }
        image_.read(at_, v);
        at_ += sizeof v;
        return v;
    }
    uint64_t uleb() {                                      // tools write more bytes than needed when they fill in a number later
        unsigned bits = 0;
        uint8_t last = 0;
        return leb(bits, last);
    }
    int64_t sleb() {
        unsigned bits = 0;
        uint8_t last = 0;
        uint64_t v = leb(bits, last);
        if ((last & 0x40) && bits < 64) v |= ~uint64_t(0) << bits;
        return static_cast<int64_t>(v);
    }

    // The number alone, without what it counts from. The signed forms are extended to 64 bits.
    uint64_t value(uint8_t form) {
        switch (form & kFormMask) {
        case kWord: case kUdata8: case kSdata8: return number<uint64_t>();
        case kUleb: return uleb();
        case kSleb: return static_cast<uint64_t>(sleb());
        case kUdata2: return number<uint16_t>();
        case kSdata2: return static_cast<uint64_t>(int64_t{number<int16_t>()});
        case kUdata4: return number<uint32_t>();
        case kSdata4: return static_cast<uint64_t>(int64_t{number<int32_t>()});
        default: good_ = false; return 0;
        }
    }

    // `header`: the RVA that kFromHeader counts from. kNone: a null pointer, which is a number 0 in every form.
    uint64_t address(uint8_t form, uint64_t header = kNone) {
        const uint64_t place = at_, from = form & kFromMask;
        const bool whole = from == 0 && ((form & kFormMask) == kWord || (form & kFormMask) == kUdata8 || (form & kFormMask) == kSdata8);
        const uint64_t number = value(form);
        if (!good_) return kNone;
        uint64_t result = kNone;
        if (whole) result = address_in(image_, place);                                      // in an image that can be moved a relocation writes it
        else if (number == 0) return kNone;
        else if (from == 0) result = number - image_.preferred_base;
        else if (from == kFromPlace) result = place + number;
        else if (from == kFromHeader && header != kNone) result = header + number;
        else good_ = false;
        return good_ && (form & kIndirect) && result != kNone ? address_in(image_, result) : result;
    }

private:
    uint64_t leb(unsigned& bits, uint8_t& last) {
        uint64_t v = 0;
        do {
            if (bits > 63) { good_ = false; return 0; }
            last = number<uint8_t>();
            v |= uint64_t(last & 0x7F) << bits;
            bits += 7;
        } while (last & 0x80);
        return good_ ? v : 0;
    }

    const Image& image_;
    uint64_t at_, end_;
    bool good_;
};

}  // namespace nue::x64recomp
