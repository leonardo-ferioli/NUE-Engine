// What the decoded functions say of every byte of the executable sections (program.h): one byte each, so that a question about an address costs no search.
#pragma once
#include "../image/image.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace nue::x64recomp {

class CodeMap {
public:
    enum Byte : uint8_t {
        kStart = 1,          // an instruction starts here
        kInside = 2,         // a later byte of an instruction. Both bits: two streams of instructions overlap
        kSeen = 4,           // reached in the function that is being decoded (blocks.cpp)
    };

    bool empty() const { return bytes_.empty(); }
    void reset(const Image& image) {
        uint64_t begin = kNone, end = 0;
        for (const Section& s : image.sections)
            if (s.execute) { begin = std::min(begin, s.rva); end = std::max(end, std::min<uint64_t>(s.rva + s.size, image.memory.size())); }
        first_ = begin;
        bytes_.assign(end > begin ? end - begin : 1, 0);
    }
    uint8_t at(uint64_t rva) const { return rva - first_ < bytes_.size() ? bytes_[rva - first_] : 0; }
    void set(uint64_t rva, uint8_t bits) { if (rva - first_ < bytes_.size()) bytes_[rva - first_] = static_cast<uint8_t>(bytes_[rva - first_] | bits); }
    void clear(uint64_t rva, uint8_t bits) { if (rva - first_ < bytes_.size()) bytes_[rva - first_] = static_cast<uint8_t>(bytes_[rva - first_] & ~bits); }

    void add(uint64_t rva, unsigned length) {
        set(rva, kStart);
        for (unsigned i = 1; i < length; ++i) set(rva + i, kInside);
    }
    void remove(uint64_t rva, unsigned length) {
        clear(rva, kStart);
        for (unsigned i = 1; i < length; ++i) clear(rva + i, kInside);
    }

private:
    uint64_t first_ = kNone;
    std::vector<uint8_t> bytes_;
};

}  // namespace nue::x64recomp
