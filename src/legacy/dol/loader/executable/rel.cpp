// REL: code that the game loads and links while it runs. A header, a table of sections, and for each module it leans on a list of relocations. The layout is as in
// decomp-toolkit's rel.rs (LICENSE-decomp-toolkit.md), and so are some of the checks: what no linker writes is damage.
#include "nue_legacy/dol/loader/executables.hpp"

#include "read.hpp"

#include <utility>

namespace nue::legacy::dol {
namespace {
enum : uint32_t {
    kId = 0x00, kNext = 0x04, kPrevious = 0x08, kSections = 0x0C, kSectionTable = 0x10, kNameOffset = 0x14, kNameSize = 0x18, kVersion = 0x1C, kBssSize = 0x20,
    kImportTable = 0x28, kImportSize = 0x2C, kPrologSection = 0x30, kEpilogSection = 0x31, kUnresolvedSection = 0x32, kBssSection = 0x33, kProlog = 0x34, kEpilog = 0x38,
    kUnresolved = 0x3C, kAlign = 0x40, kBssAlign = 0x44, kFixSize = 0x48,
};
constexpr uint32_t kMostSections = 256;         // a relocation names one with a byte
}  // namespace

bool parse_rel(std::span<const uint8_t> file, Rel& rel, std::string* error) {
    using namespace loader;
    rel = Rel();
    if (file.size() < 0x40) return give(error, "REL: %zu bytes, less than its header", file.size());
    Rel r;
    r.id = be32(file, kId);
    r.version = be32(file, kVersion);
    if (r.version < 1 || r.version > 3) return give(error, "REL: version %u; there are 1, 2 and 3", r.version);
    const uint32_t header = r.version == 1 ? 0x40 : r.version == 2 ? 0x48 : 0x4C;
    if (file.size() < header) return give(error, "REL: %zu bytes, less than its header", file.size());
    if (r.id == 0) return give(error, "REL: its number is 0, which is the program's");
    if (be32(file, kNext) || be32(file, kPrevious) || file[kBssSection]) return give(error, "REL: module %u is linked already: this is a piece of memory, not a file", r.id);
    r.name_offset = be32(file, kNameOffset);
    r.name_size = be32(file, kNameSize);
    r.bss_size = be32(file, kBssSize);
    if (r.version >= 2) {
        r.align = be32(file, kAlign);
        r.bss_align = be32(file, kBssAlign);
    }
    if (r.version >= 3) r.fix_size = be32(file, kFixSize);

    const uint32_t count = be32(file, kSections), table = be32(file, kSectionTable);
    if (count == 0 || count > kMostSections || table < header || !within(table, uint64_t(count) * 8, file.size()))
        return give(error, "REL: module %u: the table of its %u sections at %X is not in the file", r.id, count, table);
    uint32_t bss = 0;
    for (uint32_t n = 0; n < count; ++n) {
        const uint32_t word = be32(file, table + n * 8);
        const RelSection s{word & ~1u, be32(file, table + n * 8 + 4), (word & 1) != 0};
        if (s.offset == 0 && s.size) {
            if (bss) return give(error, "REL: module %u: sections %u and %u are both .bss", r.id, bss, n);
            if (n == 0) return give(error, "REL: module %u: section 0 is .bss, and the console does not look at it", r.id);     // OSLink begins with 1
            if (s.size != r.bss_size) return give(error, "REL: module %u: .bss has %X bytes in the table and %X in the header", r.id, s.size, r.bss_size);
            bss = n;
        } else if (s.offset && (s.offset < header || !within(s.offset, s.size, file.size()) || (s.execute && s.offset % 4)))
            return give(error, "REL: module %u: section %u is at %X with %X bytes, and the file has %zX", r.id, n, s.offset, s.size, file.size());
        r.sections.push_back(s);
    }
    if (!bss && r.bss_size) return give(error, "REL: module %u: the header has %X bytes of .bss, and no section is it", r.id, r.bss_size);

    const uint32_t imports = be32(file, kImportTable), bytes = be32(file, kImportSize);
    if (bytes % 8 || (bytes && imports < header) || !within(imports, bytes, file.size()))
        return give(error, "REL: module %u: the table of imports at %X with %X bytes is not in the file", r.id, imports, bytes);
    for (uint32_t at = 0; at < bytes; at += 8) {
        const RelImport i{be32(file, imports + at), be32(file, imports + at + 4)};
        if (i.offset < header || !within(i.offset, 8, file.size())) return give(error, "REL: module %u: the relocations against module %u at %X are not in the file", r.id, i.module, i.offset);
        r.imports.push_back(i);
    }

    const struct { const char* name; uint32_t section, offset; Rel::Place& place; } places[] = {
        {"prolog", file[kPrologSection], be32(file, kProlog), r.prolog},
        {"epilog", file[kEpilogSection], be32(file, kEpilog), r.epilog},
        {"unresolved", file[kUnresolvedSection], be32(file, kUnresolved), r.unresolved},
    };
    for (const auto& p : places) {
        if (p.section == 0) continue;
        if (p.section >= count || !r.sections[p.section].execute || p.offset % 4 || !within(p.offset, 4, r.sections[p.section].size))
            return give(error, "REL: module %u: its %s is at %X of section %u, where there is no code", r.id, p.name, p.offset, p.section);
        p.place = {uint8_t(p.section), p.offset};
    }
    rel = std::move(r);
    return true;
}

}  // namespace nue::legacy::dol
