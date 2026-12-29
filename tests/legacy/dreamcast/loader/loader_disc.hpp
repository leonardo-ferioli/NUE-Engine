// Discs of the Dreamcast that tests make: the description, the scrambling of a CD's boot file, tracks, and the disc out of them in memory. The files that hold such a disc are in loader_images.hpp; a file system in it, which
// needs the module `disc`, is in loader_files.hpp. Nothing here uses the loader's own code but disc_from_tracks: checksums and orders are computed by their definitions.
#pragma once

#include "nue_legacy/dreamcast/loader/disc.hpp"
#include "nue_test.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace loader_test {

using Bytes = std::vector<uint8_t>;
namespace dreamcast = nue::legacy::dreamcast;

inline void add(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }
inline void little(Bytes& out, uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) out.push_back(uint8_t(v >> 8 * i)); }
inline void set_little(uint8_t* at, uint32_t v) { for (int i = 0; i < 4; ++i) at[i] = uint8_t(v >> 8 * i); }
inline void set_big(uint8_t* at, uint32_t v) { for (int i = 0; i < 4; ++i) at[i] = uint8_t(v >> 8 * (3 - i)); }
inline uint32_t get_little(const uint8_t* at) { return uint32_t(at[0]) | uint32_t(at[1]) << 8 | uint32_t(at[2]) << 16 | uint32_t(at[3]) << 24; }
// Bytes that repeat nowhere near: what lies in the wrong place is seen.
inline Bytes noise(size_t size, uint32_t seed) {
    Bytes b(size);
    uint32_t v = seed * 2654435761u + 1;
    for (uint8_t& byte : b) { v = v * 1664525 + 1013904223; byte = uint8_t(v >> 24); }
    return b;
}

// ---------------------------------------------------------------------------------------------------- the boot area
struct Description {
    std::string device = "GD-ROM1/1", areas = "JUE", peripherals = "E000F10", product = "T-00000N", version = "V1.002", date = "20001127", boot_file = "1ST_READ.BIN", company = "NOBODY", title = "A DISC OF THE TESTS";
};
inline uint16_t checksum16(const uint8_t* bytes, size_t size, uint32_t v) {          // CRC-16, polynomial 0x1021, highest bit first
    for (size_t i = 0; i < size * 8; ++i) {
        const uint32_t bit = bytes[i / 8] >> (7 - i % 8) & 1;
        v = ((v >> 15 ^ bit) & 1 ? v << 1 ^ 0x1021 : v << 1) & 0xFFFF;
    }
    return uint16_t(v);
}
inline uint16_t description_checksum(const uint8_t* bytes, size_t size) { return checksum16(bytes, size, 0xFFFF); }
// 16 sectors. The start-up code that a real disc has behind the description is Sega's: here is noise in its place.
inline Bytes boot_area(const Description& d = {}) {
    Bytes area = noise(16 * 2048, 0x1B);
    std::memset(area.data(), ' ', 256);
    const auto text = [&](size_t at, size_t room, const std::string& value) { std::memcpy(area.data() + at, value.data(), std::min(room, value.size())); };
    text(0x00, 16, "SEGA SEGAKATANA");
    text(0x10, 16, "SEGA ENTERPRISES");
    text(0x25, 11, d.device);
    text(0x30, 8, d.areas);
    text(0x38, 8, d.peripherals);
    text(0x40, 10, d.product);
    text(0x4A, 6, d.version);
    text(0x50, 16, d.date);
    text(0x60, 16, d.boot_file);
    text(0x70, 16, d.company);
    text(0x80, 128, d.title);
    char digits[8];
    std::snprintf(digits, sizeof digits, "%04X", unsigned(description_checksum(area.data() + 0x40, 16)));
    std::memcpy(area.data() + 0x20, digits, 4);
    return area;
}

// What a tool that writes CDs for the console does with the boot file: the inverse of the ROM's order. The file is cut into parts of 2 MiB, then 1 MiB, and so on down to 32 bytes, each size as often as it fits; in a part
// the pieces of 32 bytes are taken in the order that a generator shuffles, which begins with the file's size. What is left of less than 32 bytes stays.
inline Bytes scramble(const Bytes& program) {
    Bytes stored;
    stored.reserve(program.size());
    uint32_t seed = uint32_t(program.size() & 0xFFFF);
    size_t at = 0;
    for (size_t part = 2048 * 1024; part >= 32; part /= 2) while (program.size() - at >= part) {
        std::vector<size_t> order(part / 32);
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        for (size_t i = order.size(); i-- > 0;) {
            seed = (seed * 2109 + 9273) & 0x7FFF;
            std::swap(order[i], order[size_t(((seed + 0xC000) & 0xFFFF) * uint64_t(i) >> 16)]);
            const uint8_t* piece = program.data() + at + order[i] * 32;
            stored.insert(stored.end(), piece, piece + 32);
        }
        at += part;
    }
    stored.insert(stored.end(), program.begin() + std::ptrdiff_t(at), program.end());
    return stored;
}

// ---------------------------------------------------------------------------------------------------- tracks
struct Track {
    bool audio = false;
    uint8_t mode = 1, session = 1;                                 // of a GD-ROM: 2 is the high density area
    uint32_t first = 150;                                          // FAD where it begins
    uint32_t pause = 0;                                            // sectors in `bytes` before that
    Bytes bytes;                                                   // 2048 of each sector of data, 2352 of sound (little-endian samples)
    uint32_t sector_bytes() const { return audio ? 2352 : 2048; }
    uint32_t sectors() const { return uint32_t(bytes.size() / sector_bytes()); }           // the pause with them
    uint32_t end() const { return first - pause + sectors(); }
    const uint8_t* sector(uint32_t fad) const { return bytes.data() + size_t(fad - (first - pause)) * sector_bytes(); }
};
struct TestDisc {
    bool gd_rom = true;
    std::vector<Track> tracks;
    std::unique_ptr<dreamcast::GdDisc> open(std::string* error = nullptr) const {
        std::vector<dreamcast::TrackImage> images;
        for (const Track& t : tracks) {
            dreamcast::TrackImage i;
            i.data = dreamcast::track_data(t.bytes, t.sector_bytes());
            i.sectors = t.sectors();
            i.sector_bytes = t.sector_bytes();
            i.audio = t.audio;
            i.mode = t.mode;
            i.session = t.session;
            i.before = t.pause;
            i.first = t.first;
            images.push_back(std::move(i));
        }
        return dreamcast::disc_from_tracks(std::move(images), gd_rom, error);
    }
};

inline Track sound(uint32_t first, uint32_t sectors, uint32_t seed, uint8_t session = 1, uint32_t pause = 0) {
    Track t;
    t.audio = true;
    t.session = session;
    t.first = first;
    t.pause = pause;
    t.bytes = noise(size_t(sectors + pause) * 2352, seed);
    return t;
}
inline Track data(uint32_t first, Bytes bytes, uint8_t session, uint8_t mode = 1) {
    Track t;
    t.mode = mode;
    t.session = session;
    t.first = first;
    t.bytes = std::move(bytes);
    t.bytes.resize((t.bytes.size() + 2047) / 2048 * 2048, 0);
    return t;
}
// A GD-ROM around the bytes of its third track: a data and an audio track in the first area. With `last`, a fourth one with sound and a fifth one with these data at the end.
inline constexpr uint32_t kFourthTrack = 46000, kLastTrack = 46300;                        // FAD
inline TestDisc gd_rom(Bytes third, Bytes last = {}) {
    TestDisc d;
    d.tracks.push_back(data(150, noise(300 * 2048, 1), 1));
    d.tracks.push_back(sound(600, 310, 2));
    d.tracks.push_back(data(45150, std::move(third), 2));
    if (last.empty()) return d;
    d.tracks.push_back(sound(kFourthTrack, 75, 4, 2));
    d.tracks.push_back(data(kLastTrack, std::move(last), 2));
    return d;
}
// A CD that the console boots: a session with sound, and one with data of mode 2, which its boot ROM looks for. 302 sectors, as homebrew has them, and the distance between two sessions put the data at logical block 11702.
inline constexpr uint32_t kCdData = 11852;                         // FAD
inline TestDisc boot_cd(Bytes program_track) {
    TestDisc d;
    d.gd_rom = false;
    d.tracks.push_back(sound(150, 302, 5));
    d.tracks.push_back(data(kCdData, std::move(program_track), 2, 2));
    return d;
}

// ---------------------------------------------------------------------------------------------------- files
class Folder {                                                     // for one test, gone when it ends
public:
    explicit Folder(const std::string& name) : path_(std::filesystem::temp_directory_path() / ("nue_dreamcast_" + name + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) { std::filesystem::create_directories(path_); }
    ~Folder() { std::error_code e; std::filesystem::remove_all(path_, e); }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    std::string name(const std::string& file) const { return (path_ / file).string(); }
    std::string write(const std::string& file, const Bytes& bytes) const {
        const std::string path = name(file);
        std::FILE* f = std::fopen(path.c_str(), "wb");
        CHECK(f != nullptr);
        if (f) { CHECK_EQ(std::fwrite(bytes.data(), 1, bytes.size(), f), bytes.size()); std::fclose(f); }
        return path;
    }
    std::string write(const std::string& file, const std::string& text) const { return write(file, Bytes(text.begin(), text.end())); }
private:
    std::filesystem::path path_;
};
inline bool contains(const std::string& text, const char* piece) {
    if (text.find(piece) != std::string::npos) return true;
    std::printf("  \"%s\" does not say \"%s\"\n", text.c_str(), piece);
    return false;
}

}  // namespace loader_test
