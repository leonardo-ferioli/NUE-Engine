// DOL: a header of 0x100 bytes with room for seven sections of code and eleven of data, and their bytes. It has no names, no relocations and no symbols.
//
//   0x00 offsets in the file (7 + 11)   0x48 addresses (7 + 11)   0x90 sizes (7 + 11)   0xD8 .bss, its size   0xE0 entry
//
// The layout is as in decomp-toolkit's dol.rs (LICENSE-decomp-toolkit.md).
#include "nue_legacy/dol/loader/executables.hpp"

#include "executable/dol_size.hpp"
#include "read.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dol {
namespace {
constexpr uint32_t kText = 7, kAll = 7 + 11, kHeader = 0x100;
constexpr uint32_t kOffsets = 0x00, kAddresses = 0x48, kSizes = 0x90, kBss = 0xD8, kBssSize = 0xDC, kEntry = 0xE0;
}  // namespace

uint64_t loader::dol_file_size(std::span<const uint8_t, 0x100> header) {
    uint64_t end = kHeader;
    for (uint32_t n = 0; n < kAll; ++n)
        if (const uint32_t size = be32(header, kSizes + n * 4)) end = std::max(end, uint64_t(be32(header, kOffsets + n * 4)) + size);
    return end;
}

bool parse_dol(std::span<const uint8_t> file, Dol& dol, std::string* error) {
    using namespace loader;
    dol = Dol();
    if (file.size() < kHeader) return give(error, "DOL: %zu bytes, less than its header", file.size());
    Dol d;
    for (uint32_t n = 0; n < kAll; ++n) {
        const DolSection s{be32(file, kOffsets + n * 4), be32(file, kAddresses + n * 4), be32(file, kSizes + n * 4), n < kText};
        if (s.size == 0) continue;
        const char* const kind = s.text ? "text" : "data";
        const uint32_t number = s.text ? n : n - kText;
        if (s.offset < kHeader || !within(s.offset, s.size, file.size()))
            return give(error, "DOL: %s section %u is at %X with %X bytes, and the file has %zX", kind, number, s.offset, s.size, file.size());
        if (!within(s.address, s.size, 1ull << 32) || (s.text && s.address % 4)) return give(error, "DOL: %s section %u cannot lie at %08X with %X bytes", kind, number, s.address, s.size);
        d.sections.push_back(s);
    }
    d.bss_address = be32(file, kBss);
    d.bss_size = be32(file, kBssSize);
    d.entry = be32(file, kEntry);
    if (!within(d.bss_address, d.bss_size, 1ull << 32)) return give(error, "DOL: .bss cannot lie at %08X with %X bytes", d.bss_address, d.bss_size);

    std::vector<DolSection> by_address = d.sections;
    std::sort(by_address.begin(), by_address.end(), [](const DolSection& a, const DolSection& b) { return a.address < b.address; });
    for (size_t n = 1; n < by_address.size(); ++n)
        if (by_address[n].address - by_address[n - 1].address < by_address[n - 1].size)
            return give(error, "DOL: the sections at %08X and %08X lie over each other", by_address[n - 1].address, by_address[n].address);

    const bool starts = d.entry % 4 == 0 && std::any_of(d.sections.begin(), d.sections.end(), [&](const DolSection& s) { return s.text && d.entry >= s.address && within(d.entry - s.address, 4, s.size); });
    if (!starts) return give(error, "DOL: it starts at %08X, where it has no code", d.entry);
    dol = std::move(d);
    return true;
}

}  // namespace nue::legacy::dol
