// Where the .eh_frame of an image is. The title's own unwinder asks for it (sceKernelGetModuleInfoForUnwind) and walks the guest's stack with it.
//
// PT_GNU_EH_FRAME should name a header that says it. The files of this console have it in three ways: the header; some bytes that begin before the header, whose numbers then
// count from there; and only the header's search table, with .eh_frame before it. src/legacy/x64/image/eh_frame.cpp finds the functions of an image the same way.
#include "images.hpp"

#include <algorithm>

namespace nue::legacy::ps4::process {
namespace {

constexpr uint64_t kNone = ~0ull;

class Finder {
public:
    explicit Finder(const Image& m) : m_(m), header_(m.eh_frame_hdr - m.base), end_(header_ + m.eh_frame_hdr_bytes) {}

    uint64_t find() const {
        if (const uint64_t at = named_by(header_, header_); at != kNone) return at;
        uint32_t word = 0;
        for (uint64_t at = header_ + 1; at + 12 <= end_ && get(at, word); ++at) {
            if (word != kUsualHeader) continue;
            for (const uint64_t zero : {header_, at}) if (const uint64_t frame = named_by(at, zero); frame != kNone) return frame;
        }
        return before_table();
    }
    // With the length of 0 that ends it. What does not end that way ends with the last record that is inside the image.
    uint64_t length(uint64_t frame) const {
        uint64_t at = frame;
        for (Record r = record(at); r.kind != Kind::None; r = record(at)) {
            at = r.next;
            if (r.kind == Kind::End) break;
        }
        return at - frame;
    }

private:
    static constexpr uint32_t kUsualHeader = 0x3B031B01;                // version 1 and the three forms every linker writes
    enum class Kind { None, End, Common, Function };
    struct Record { Kind kind = Kind::None; uint64_t next = 0, common = 0; };       // `common`: of a function's, the shared one it names

    template <class T> bool get(uint64_t rva, T& out) const { return m_.read(m_.base + rva, out); }
    bool there(uint64_t rva) const { return rva < m_.size; }

    Record record(uint64_t at) const {
        uint32_t length = 0, id = 0;
        if (!there(at) || !get(at, length)) return {};
        if (length == 0) return {Kind::End, at + 4, 0};
        if (length < 8 || length >= 0xFFFFFFF0 || !m_.has(m_.base + at, 4 + uint64_t(length)) || !get(at + 4, id)) return {};
        return {id == 0 ? Kind::Common : Kind::Function, at + 4 + length, at + 4 - id};
    }
    bool common_at(uint64_t at) const {
        uint8_t version = 0;
        return record(at).kind == Kind::Common && get(at + 8, version) && (version == 1 || version == 3 || version == 4);
    }

    // The .eh_frame that a header at `at` names, when its numbers count as if it were at `zero`.
    uint64_t named_by(uint64_t at, uint64_t zero) const {
        struct { uint8_t version, frame, count, table; } form{};
        if (at + 8 > end_ || !get(at, form) || form.version != 1) return kNone;
        uint64_t value = 0, count = 1;
        const unsigned size = (form.frame & 15) == 3 || (form.frame & 15) == 11 ? 4 : 8;
        if ((form.frame & 15) != 0 && size == 8 && (form.frame & 7) != 4) return kNone;
        if (size == 4) {
            int32_t v = 0;
            if (!get(at + 4, v)) return kNone;
            value = (form.frame & 15) == 3 ? uint64_t(uint32_t(v)) : uint64_t(int64_t(v));
        } else if (!get(at + 4, value)) return kNone;
        switch (form.frame & 0xF0) {
        case 0x00: value -= m_.file.lowest; break;                      // an address, as the image was linked
        case 0x10: value += zero + 4; break;                            // from its own place
        case 0x30: value += zero; break;                                // from the header
        default: return kNone;
        }
        if (uint32_t n = 0; form.count == 3 && get(at + 4 + size, n)) count = n;
        const bool empty = count == 0 && record(value).kind == Kind::End;
        return there(value) && (empty || common_at(value)) ? value : kNone;
    }

    // Only pairs (function, record), counted from where the table is: .eh_frame begins with the first of these records, or with the shared one before it.
    uint64_t before_table() const {
        uint64_t first = kNone;
        for (uint64_t at = header_; at + 8 <= end_; at += 8) {
            int32_t function = 0, entry = 0;
            if (!get(at, function) || !get(at + 4, entry)) return kNone;
            const uint64_t described = header_ + uint64_t(int64_t(entry));
            const Record r = record(described);
            if (r.kind != Kind::Function || !common_at(r.common)) return kNone;
            first = std::min({first, described, r.common});
        }
        return first;
    }

    const Image& m_;
    const uint64_t header_, end_;
};

}  // namespace

bool find_unwind(Image& m) {
    if (!m.eh_frame_hdr) return true;
    const Finder finder(m);
    const uint64_t frame = finder.find();
    if (frame == kNone) return false;
    m.eh_frame = m.base + frame;
    m.eh_frame_bytes = finder.length(frame);
    return true;
}

}  // namespace nue::legacy::ps4::process
