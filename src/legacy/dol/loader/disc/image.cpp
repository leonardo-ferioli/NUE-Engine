// A plain image of a GameCube's disc: every byte where the drive finds it, or cut behind the last file.
#include "disc/contents.hpp"
#include "disc/layout.hpp"
#include "executable/dol_size.hpp"
#include "nue_legacy/dol/loader/executables.hpp"
#include "read.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dol {
namespace {
using namespace loader;

// Images that are packed or encrypted, by their first bytes. What reads them is a tool of its own; the message says what the file is, so that nobody looks for a damage.
const char* packed(std::span<const uint8_t> start) {
    static constexpr struct { uint8_t bytes[4]; const char* name; } kKinds[] = {
        {{'C', 'I', 'S', 'O'}, "a compact image (CISO)"}, {{0x01, 0xC0, 0x0B, 0xB1}, "a compressed image (GCZ)"}, {{'W', 'I', 'A', 1}, "a compressed image (WIA)"},
        {{'R', 'V', 'Z', 1}, "a compressed image (RVZ)"}, {{'W', 'B', 'F', 'S'}, "a Wii backup (WBFS)"}, {{0xAE, 0x0F, 0x38, 0xA2}, "a game inside another disc (TGC)"},
    };
    for (const auto& k : kKinds) if (std::memcmp(start.data(), k.bytes, 4) == 0) return k.name;
    return nullptr;
}
}  // namespace

std::unique_ptr<Disc> open_image(const std::string& path, std::string* error) {
    const char* const name = path.c_str();
    const auto fail = [](bool) { return nullptr; };
    const std::shared_ptr<HostFile> file = HostFile::open(path);
    if (!file) return fail(give(error, "%s: it cannot be opened", name));
    const uint64_t size = file->size();
    auto disc = std::make_unique<AssembledDisc>();
    AssembledDisc& d = *disc;
    d.boot_.resize(kBootBytes);
    d.bi2_.resize(kBi2Bytes);
    if (size < kLoaderOffset || !file->read(0, d.boot_) || !file->read(kBi2Offset, d.bi2_)) return fail(give(error, "%s: %llu bytes are no disc", name, static_cast<unsigned long long>(size)));
    if (const char* const kind = packed(d.boot_)) return fail(give(error, "%s: %s. Convert it to a plain image, or extract its files", name, kind));

    DiscHeader header;
    if (!parse_disc_header(d.boot_, header, error)) return nullptr;
    if (header.wii) return fail(give(error, "%s: a Wii's disc, whose content is encrypted. Extract its files with a tool that has the console's keys, and open the folder", name));
    if (!within(header.fst_offset, header.fst_size, size)) return fail(give(error, "%s: the image ends before its file table", name));
    d.fst_.resize(header.fst_size);
    std::vector<FstEntry> table;
    if (!file->read(header.fst_offset, d.fst_)) return fail(give(error, "%s: the file table cannot be read", name));
    if (!parse_fst(d.fst_, 0, table, error)) return nullptr;
    for (const FstEntry& e : table)
        if (!e.directory && !within(e.offset, e.size, size)) return fail(give(error, "%s: the image ends inside or before the file %s", name, e.name.c_str()));

    uint8_t start[0x100] = {};
    uint64_t length = 0;
    if (within(header.dol_offset, sizeof start, size) && file->read(header.dol_offset, start)) length = dol_file_size(start);
    if (length == 0 || !within(header.dol_offset, length, size)) return fail(give(error, "%s: there is no whole program at %X", name, header.dol_offset));
    d.dol_.resize(size_t(length));
    Dol dol;
    if (!file->read(header.dol_offset, d.dol_)) return fail(give(error, "%s: the program cannot be read", name));
    if (!parse_dol(d.dol_, dol, error)) return nullptr;

    d.contents.add(0, size, path);
    d.contents.grow(kGameCubeDisc);
    return disc;
}

}  // namespace nue::legacy::dol
