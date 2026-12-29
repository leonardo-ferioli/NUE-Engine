// Files without a description: the data of one track (.iso, .bin, .img), and a program without a disc. What they are is found in their bytes.
#include "sheet.hpp"

#include "sector.hpp"

#include <algorithm>
#include <cstring>
#include <exception>

namespace nue::legacy::dreamcast {
namespace {

constexpr uint32_t kDescriptor = 16;                               // the sector with the volume descriptor, from the start of the track
constexpr uint32_t kProgramRoom = kStackTop - kProgram;

uint32_t word(const uint8_t* at) { return uint32_t(at[0]) | uint32_t(at[1]) << 8 | uint32_t(at[2]) << 16 | uint32_t(at[3]) << 24; }

bool data_of(TrackImage& t, uint32_t sector, uint8_t out[kDataBytes]) {
    uint8_t kept[kLargestSector];
    if (sector >= t.sectors || !t.data->read(sector, kept)) return false;
    std::memcpy(out, kept + data_offset(t, kept), kDataBytes);
    return true;
}
bool has_descriptor(TrackImage& t) {
    uint8_t data[kDataBytes];
    return data_of(t, kDescriptor, data) && data[0] == 1 && !std::memcmp(data + 1, "CD001", 5);
}
bool has_description(TrackImage& t) {
    uint8_t data[kDataBytes];
    return data_of(t, 0, data) && !std::memcmp(data, "SEGA SEGAKATANA", 15);
}

// The file system counts blocks from the start of the disc, not of the track. Its root folder begins with an entry for itself, which holds its block: found in the track, the distance is where the track begins.
bool block_of_track(TrackImage& t, uint32_t* block) {
    uint8_t data[kDataBytes];
    if (!has_descriptor(t) || !data_of(t, kDescriptor, data)) return false;
    const uint32_t root = word(data + 156 + 2);
    const auto is_root = [&](uint32_t sector) { return data_of(t, sector, data) && data[0] >= 34 && data[32] == 1 && data[33] == 0 && word(data + 2) == root; };
    if (is_root(root)) { *block = 0; return true; }
    if (root >= kHighDensityFad - disc::kLeadIn && is_root(root - (kHighDensityFad - disc::kLeadIn))) { *block = kHighDensityFad - disc::kLeadIn; return true; }
    // It stands near the descriptors, or, in images whose files were sorted, at the end.
    constexpr uint32_t kNear = 4096;
    for (uint32_t sector = kDescriptor + 1; sector < std::min(t.sectors, kNear); ++sector) if (sector <= root && is_root(sector)) { *block = root - sector; return true; }
    for (uint32_t sector = t.sectors; sector-- > (t.sectors > kNear ? t.sectors - kNear : kNear);) if (sector <= root && is_root(sector)) { *block = root - sector; return true; }
    return false;
}

}  // namespace

std::unique_ptr<GdDisc> read_image(const Opened& file, const std::string& name, std::string* error) {
    const auto fail = [&](const std::string& message) { *error = message; return nullptr; };
    if (!file->size()) return fail("the file is empty");
    uint8_t begin[kRawBytes] = {};
    file->read(0, begin, size_t(std::min<uint64_t>(file->size(), sizeof begin)));
    if (!std::memcmp(begin, "\x7F" "ELF", 4)) return fail("this is an ELF file: the flat program that objcopy -O binary makes of it is needed");
    if (!std::memcmp(begin, "MComprHD", 8)) return fail("this is a compressed image: it is opened with the module chd and dreamcast/loader/chd.hpp");

    for (const uint32_t bytes : {kRawBytes, kLargestSector, kDataBytes, 2336u}) {
        TrackImage t;
        t.sector_bytes = bytes;
        t.mode = bytes == 2336 ? 2 : 1;
        t.sectors = uint32_t(std::min<uint64_t>(file->size() / bytes, UINT32_MAX));
        t.data = sectors_of(file, 0, bytes);
        if (bytes >= kRawBytes) {
            uint8_t second[kLargestSector];
            const uint32_t address = address_of(begin);
            if (!address || t.sectors < 2 || !t.data->read(1, second) || address_of(second) != address + 1) continue;
        }
        if (!has_descriptor(t) && !has_description(t)) continue;
        uint32_t block = 0;
        const bool known = block_of_track(t, &block);
        if (bytes < kRawBytes || (known && address_of(begin) != block + disc::kLeadIn)) t.first = block + disc::kLeadIn;       // otherwise its sectors say it
        const bool gd_rom = t.first == kHighDensityFad || address_of(begin) == kHighDensityFad;
        t.session = gd_rom ? 2 : 1;
        if (gd_rom) { t.first = kHighDensityFad; t.number = 3; }
        std::vector<TrackImage> tracks;
        tracks.push_back(std::move(t));
        return disc_from_tracks(std::move(tracks), gd_rom, error);
    }

    const std::string kind = upper(name.size() > 4 ? name.substr(name.size() - 4) : name);
    if (kind == ".ISO" || kind == ".IMG") return fail("there is neither a file system nor the description of a Dreamcast disc in it");
    if (file->size() > kProgramRoom) return fail("there is no file system in it, and as a program it is too long for the console's memory");
    std::vector<uint8_t> program(size_t(file->size()));
    if (!file->read(0, program.data(), program.size())) return fail("the file cannot be read");
    return disc_from_program(std::move(program), name.substr(0, name.find_last_of('.')));
}

std::unique_ptr<GdDisc> open_disc(const std::string& path, std::string* error) {
    std::string wrong;
    std::unique_ptr<GdDisc> disc;
    try {
        std::filesystem::path found;
        if (const Opened file = find_file(path, &found)) {
            const std::string name = path.substr(path.find_last_of("/\\") + 1), kind = upper(name.size() > 4 ? name.substr(name.size() - 4) : std::string());
            disc = kind == ".GDI" ? read_gdi(file, found, &wrong) : kind == ".CUE" ? read_cue(file, found, &wrong) : kind == ".CDI" ? read_cdi(file, &wrong) : read_image(file, name, &wrong);
        } else wrong = "it cannot be opened";
    } catch (const std::exception& e) {                            // names that cannot be converted, no memory
        wrong = e.what();
    }
    if (!disc && error) *error = path + ": " + wrong;
    return disc;
}

}  // namespace nue::legacy::dreamcast
