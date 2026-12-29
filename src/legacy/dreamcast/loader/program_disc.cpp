// A disc around one program, for homebrew that is not on any: a GD-ROM whose third track has a description, an ISO 9660 file system (ECMA-119) with one file, and that file.
#include "sector.hpp"

#include "nue_legacy/dreamcast/loader/boot_info.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast {
namespace {

constexpr uint32_t kFirstBlock = kHighDensityFad - disc::kLeadIn;
enum Part : uint32_t { kDescriptor = 16, kTerminator, kPathsLittle, kPathsBig, kRoot, kFile };      // sectors from the start of the track
constexpr char kFileName[] = "1ST_READ.BIN", kDate[] = "20000101";

void text(uint8_t* at, size_t room, const std::string& value) {
    std::memset(at, ' ', room);
    std::memcpy(at, value.data(), std::min(room, value.size()));
}
void little(uint8_t* at, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) at[i] = uint8_t(v >> 8 * i); }
void big(uint8_t* at, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) at[i] = uint8_t(v >> 8 * (bytes - 1 - i)); }
void both(uint8_t* at, uint32_t v, int bytes) { little(at, v, bytes); big(at + bytes, v, bytes); }

// An entry of a folder; returns its length. A name of one byte 0 or 1 is the folder itself or the one above.
size_t entry(uint8_t* at, uint32_t sector, uint32_t size, bool folder, const std::string& name) {
    const size_t length = 33 + name.size() + (name.size() + 1) % 2;
    at[0] = uint8_t(length);
    both(at + 2, kFirstBlock + sector, 4);
    both(at + 10, size, 4);
    at[18] = 100, at[19] = 1, at[20] = 1;                          // 1 January 2000
    at[25] = folder ? 2 : 0;
    both(at + 28, 1, 2);
    at[32] = uint8_t(name.size());
    std::memcpy(at + 33, name.data(), name.size());
    return length;
}

void describe(uint8_t* at, const std::string& title) {
    text(at, 256, "");
    text(at + 0x00, 16, "SEGA SEGAKATANA");
    text(at + 0x10, 16, "SEGA ENTERPRISES");
    text(at + 0x30, 8, "JUE");
    text(at + 0x38, 8, "E000F10");                                 // VGA and every device there is, none of them needed: what the tools for homebrew write
    text(at + 0x40, 10, "NONE");
    text(at + 0x4A, 6, "V1.000");
    text(at + 0x50, 16, kDate);
    text(at + 0x60, 16, kFileName);
    text(at + 0x80, 128, title);
    constexpr char kDigits[] = "0123456789ABCDEF";
    const uint16_t sum = boot_info_checksum(at);
    text(at + 0x20, 16, "     GD-ROM1/1");
    for (int i = 0; i < 4; ++i) at[0x20 + i] = uint8_t(kDigits[sum >> (12 - 4 * i) & 15]);
}

}  // namespace

std::unique_ptr<GdDisc> disc_from_program(std::vector<uint8_t> program, const std::string& title) {
    const uint32_t size = uint32_t(program.size()), sectors = kFile + (size + kDataBytes - 1) / kDataBytes;
    std::vector<uint8_t> image(size_t(sectors) * kDataBytes, 0);
    const auto at = [&](uint32_t sector) { return image.data() + size_t(sector) * kDataBytes; };
    describe(at(0), title);

    uint8_t* d = at(kDescriptor);
    d[0] = 1, d[6] = 1;
    std::memcpy(d + 1, "CD001", 5);
    text(d + 8, 32, "SEGAKATANA");
    text(d + 40, 32, "PROGRAM");
    both(d + 80, kFirstBlock + sectors, 4);
    both(d + 120, 1, 2);
    both(d + 124, 1, 2);
    both(d + 128, kDataBytes, 2);
    both(d + 132, 10, 4);                                          // bytes of the path table: one entry, the root
    little(d + 140, kFirstBlock + kPathsLittle, 4);
    big(d + 148, kFirstBlock + kPathsBig, 4);
    entry(d + 156, kRoot, kDataBytes, true, std::string(1, '\0'));
    text(d + 190, 623, "");                                        // publisher and the like, none
    for (const uint32_t date : {813u, 830u, 847u, 864u}) std::memset(d + date, '0', 16);
    std::memcpy(d + 813, kDate, 8);
    d[881] = 1;
    uint8_t* end = at(kTerminator);
    end[0] = 255, end[6] = 1;
    std::memcpy(end + 1, "CD001", 5);

    for (const bool is_big : {false, true}) {
        uint8_t* path = at(is_big ? kPathsBig : kPathsLittle);
        path[0] = 1;
        (is_big ? big : little)(path + 2, kFirstBlock + kRoot, 4);
        (is_big ? big : little)(path + 6, 1, 2);
    }
    uint8_t* root = at(kRoot);
    root += entry(root, kRoot, kDataBytes, true, std::string(1, '\0'));
    root += entry(root, kRoot, kDataBytes, true, std::string(1, '\1'));
    entry(root, kFile, size, false, std::string(kFileName) + ";1");
    if (size) std::memcpy(at(kFile), program.data(), size);

    // The first area as every GD-ROM has it: a track with data and one with sound. There is nothing on them.
    constexpr uint32_t kShortest = 300;                            // sectors of a track, and two seconds of pause before the sound
    std::vector<TrackImage> tracks(3);
    for (TrackImage& t : tracks) t.sectors = 1, t.session = 1, t.after = kShortest - 1;
    tracks[0].data = track_data(std::vector<uint8_t>(kDataBytes, 0), kDataBytes);
    tracks[1].data = track_data(std::vector<uint8_t>(kRawBytes, 0), kRawBytes);
    tracks[1].audio = true;
    tracks[1].sector_bytes = kRawBytes;
    tracks[1].gap = disc::kLeadIn;
    tracks[2].data = track_data(std::move(image), kDataBytes);
    tracks[2].sectors = sectors;
    tracks[2].session = 2;
    tracks[2].after = kGdLeadOutFad - kHighDensityFad - std::min(sectors, kGdLeadOutFad - kHighDensityFad);
    return disc_from_tracks(std::move(tracks), true);
}

}  // namespace nue::legacy::dreamcast
