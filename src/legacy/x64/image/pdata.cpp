// .pdata of a PE image: the extent of every function that is not a leaf, and the pieces that belong to another function (image.h).
//
// An entry whose UNWIND_INFO is chained describes a piece: a cold block that was moved away, or the part of a function that begins after more registers were
// saved. It names the entry it goes on from, which can be a piece itself; the function is at the end of the chain. An entry can also refer to another entry in
// place of an UNWIND_INFO (the lowest bit of its RVA is set): that is a piece too.
#include "pe.h"

#include <algorithm>

namespace nue::x64recomp {
namespace {

constexpr int kLongestChain = 32;

// Whose code `entry` is: fills handler_data, fragment and parent of `out`.
bool follow(const Image& image, RuntimeFunction entry, UnwindFunction& out, std::string& error) {
    const uint32_t first = entry.begin;
    for (int links = 0; links <= kLongestChain; ++links) {
        const uint32_t at = entry.unwind;
        if (at & 1) {
            if (!image.read(at & ~1u, entry)) return damaged(error, "an entry of .pdata refers to one outside the image", at);
            continue;
        }
        UnwindInfo info;
        if (!read_unwind_info(image, at, info)) return damaged(error, "the UNWIND_INFO of a function is outside the image", first);
        if (info.version != 1 && info.version != 2)
            return damaged(error, ("UNWIND_INFO of version " + std::to_string(info.version) + ", and only 1 and 2 are known; the function").c_str(), first);
        if (out.handler_data == kNone) out.handler_data = at;
        if (!(info.flags & UnwindInfo::kChained)) {
            if (links == 0) return true;
            if (entry.begin == first) return damaged(error, "an entry of .pdata is chained to itself", first);
            out.fragment = true;
            out.parent = entry.begin;
            return true;
        }
        if (!image.read(info.after, entry)) return damaged(error, "a chained UNWIND_INFO runs out of the image", at);
    }
    return damaged(error, "a chain of entries of .pdata does not end", first);
}

}  // namespace

bool read_unwind_info(const Image& image, uint64_t rva, UnwindInfo& out) {
    uint8_t head[4];                                                       // version and flags, bytes of the prologue, number of unwind codes, frame register
    if (!image.read(rva, head)) return false;
    out.version = head[0] & 7;
    out.flags = head[0] >> 3;
    out.after = rva + 4 + 2 * ((uint64_t(head[2]) + 1) & ~uint64_t(1));    // codes of 2 bytes, always an even number of them
    return true;
}

bool read_pdata(Image& image, uint64_t pdata_rva, uint64_t pdata_bytes, std::string& error) {
    image.unwind.clear();
    if (!image.inside(pdata_rva, pdata_bytes) || pdata_bytes % sizeof(RuntimeFunction))
        return damaged(error, "the table of functions (.pdata) is damaged", pdata_rva);
    image.unwind.reserve(pdata_bytes / sizeof(RuntimeFunction));
    for (uint64_t at = pdata_rva; at < pdata_rva + pdata_bytes; at += sizeof(RuntimeFunction)) {
        RuntimeFunction entry;
        if (!image.read(at, entry)) return damaged(error, "the table of functions (.pdata) is damaged", at);
        if (entry.begin == entry.end) continue;                            // padding, or a function without a byte of code
        const Section* code = image.section_of(entry.begin);
        if (entry.begin > entry.end || !code || !code->execute || entry.end > code->rva + code->size)
            return damaged(error, "an entry of .pdata is not about code", at);
        UnwindFunction f;
        f.extent = {entry.begin, entry.end};
        if (!follow(image, entry, f, error)) return false;
        image.unwind.push_back(f);
    }
    const std::vector<UnwindFunction>& list = image.unwind;
    std::sort(image.unwind.begin(), image.unwind.end(), [](const UnwindFunction& a, const UnwindFunction& b) { return a.extent.begin < b.extent.begin; });
    for (size_t i = 1; i < list.size(); ++i)
        if (list[i].extent.begin < list[i - 1].extent.end) return damaged(error, "two entries of .pdata overlap", list[i].extent.begin);
    for (const UnwindFunction& f : list) {
        if (!f.fragment) continue;
        const auto parent = std::lower_bound(list.begin(), list.end(), f.parent, [](const UnwindFunction& a, uint64_t b) { return a.extent.begin < b; });
        if (parent == list.end() || parent->extent.begin != f.parent || parent->fragment)
            return damaged(error, "a piece of a function is chained to one that .pdata does not have", f.extent.begin);
    }
    return read_frame_handlers(image, error);
}

}  // namespace nue::x64recomp
