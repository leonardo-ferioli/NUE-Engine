// Discs that the tests write, and what every one of them has to answer. The sectors, sheets and compressed files are made here by their definitions, with nothing of the module but ImageBuilder, whose own test takes its images
// apart (test_builder.cpp).
#pragma once

#include "nue_legacy/disc/iso9660.hpp"
#include "nue_test.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace disc_test {

namespace disc = nue::legacy::disc;
using Bytes = std::vector<uint8_t>;

// For names: CHECK_STR of a temporary string would look at it when it is gone.
inline bool same(const std::string& a, const std::string& b) { if (a != b) std::printf("  \"%s\" is not \"%s\"\n", a.c_str(), b.c_str()); return a == b; }

inline void add(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }
inline void add_little(Bytes& out, uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) out.push_back(uint8_t(v >> 8 * i)); }
inline uint32_t little(const uint8_t* p, int bytes) { uint32_t v = 0; for (int i = 0; i < bytes; ++i) v |= uint32_t(p[i]) << 8 * i; return v; }
inline uint32_t big(const uint8_t* p, int bytes) { uint32_t v = 0; for (int i = 0; i < bytes; ++i) v = v << 8 | p[i]; return v; }
inline void set_both(uint8_t* p, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) p[i] = p[2 * bytes - 1 - i] = uint8_t(v >> 8 * i); }

// Bytes that repeat nowhere near: what comes from the wrong place is seen.
inline Bytes noise(size_t size, uint32_t seed) {
    Bytes b(size);
    uint32_t v = seed * 2654435761u + 12345;
    for (uint8_t& byte : b) { v = v * 1664525 + 1013904223; byte = uint8_t(v >> 24); }
    return b;
}
inline Bytes part(const Bytes& b, size_t at, size_t size) { return Bytes(b.begin() + std::ptrdiff_t(std::min(at, b.size())), b.begin() + std::ptrdiff_t(std::min(at + size, b.size()))); }

// ---------------------------------------------------------------------------------------------------- the files of a disc
struct Contents {
    std::vector<std::pair<std::string, Bytes>> files = {
        {"SYSTEM.CNF", {'B', 'O', 'O', 'T', '\r', '\n'}},
        {"DATA/A.BIN", noise(5000, 1)},                            // three sectors, the last not full
        {"DATA/SUB/B.BIN", noise(4096, 2)},                        // two, both full
        {"DATA/EMPTY.BIN", {}},
        {"Z.BIN", noise(2049, 3)},
    };
    Bytes image() const {
        disc::ImageBuilder builder;
        for (const auto& [path, bytes] : files) builder.add(path, bytes);
        return builder.build("TEST_DISC");
    }
};

// What a loader does, on any form of image: a file by its path in every way of writing it, by its sector, and pieces of it.
inline void check_files(disc::Disc& d, const Contents& contents = {}, const char* volume = "TEST_DISC") {
    disc::FileSystem files;
    std::string error;
    if (!files.mount(d, &error)) { std::printf("  mount: %s\n", error.c_str()); CHECK(false); return; }
    if (volume) CHECK(same(files.volume(), volume));
    for (const auto& [path, bytes] : contents.files) {
        std::string lower = path, back = "\\" + path + ";1";
        for (char& c : lower) if (c >= 'A' && c <= 'Z') c = char(c + 32);
        std::replace(back.begin(), back.end(), '/', '\\');
        disc::File file;
        for (const std::string& name : {path, lower, back, "/" + path, path + ";1"}) {
            file = {};
            CHECK(files.find(name, &file));
            CHECK_EQ(size_t(file.size), bytes.size());
            CHECK(!file.folder);
        }
        CHECK(same(file.name, path.substr(path.find_last_of('/') + 1)));
        Bytes got;
        CHECK(files.read_all(path, &got));
        CHECK(got == bytes);
        std::string found;
        if (bytes.empty()) continue;
        CHECK(files.at_sector(file.sector, &found));
        CHECK(same(found, path));
        CHECK(files.at_sector(file.sector + uint32_t((bytes.size() - 1) / 2048), &found));
        CHECK(same(found, path));
        if (bytes.size() <= 2048) continue;
        uint8_t across[13];                                        // from an odd place over the end of a sector
        const uint32_t count = uint32_t(std::min<size_t>(sizeof across, bytes.size() - 2043));
        CHECK_EQ(files.read(file, 2043, across, sizeof across), count);
        CHECK(std::equal(across, across + count, bytes.begin() + 2043));
    }
    disc::File none;
    CHECK(!files.find("DATA/C.BIN", &none));
    CHECK(!files.find("A.BIN", &none));                            // it is in a folder
}

// ---------------------------------------------------------------------------------------------------- whole sectors
inline uint8_t bcd(uint32_t v) { return uint8_t(v / 10 * 16 + v % 10); }
// `time`: from 0:00:00. `form2`: 2324 bytes of data rather than 2048. The checks behind the data are noise: nothing here reads them.
inline Bytes raw_sector(const uint8_t* data, uint32_t time, int mode, bool form2 = false) {
    Bytes s = noise(2352, time);
    s[0] = s[11] = 0;
    std::fill(s.begin() + 1, s.begin() + 11, uint8_t(0xFF));
    s[12] = bcd(time / 75 / 60);
    s[13] = bcd(time / 75 % 60);
    s[14] = bcd(time % 75);
    s[15] = uint8_t(mode);
    if (mode == 2) for (int i : {16, 20}) { s[size_t(i)] = 0; s[size_t(i) + 1] = 0; s[size_t(i) + 2] = form2 ? 0x28 : 0x08; s[size_t(i) + 3] = 0; }
    std::copy_n(data, form2 ? 2324 : 2048, s.begin() + (mode == 2 ? 24 : 16));
    return s;
}
inline Bytes raw_image(const Bytes& image, int mode, uint32_t first_time = 150) {
    Bytes out;
    for (size_t i = 0; i < image.size() / 2048; ++i) add(out, raw_sector(image.data() + i * 2048, first_time + uint32_t(i), mode));
    return out;
}

// ---------------------------------------------------------------------------------------------------- files on this machine
class Folder {                                                     // for one test, gone when it ends. Declare it before the disc that reads from it
public:
    explicit Folder(const std::string& name) : path_(std::filesystem::temp_directory_path() / ("nue_disc_" + name + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) { std::filesystem::create_directories(path_); }
    ~Folder() { std::error_code e; std::filesystem::remove_all(path_, e); }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    std::string name(const std::string& file) const { return text(file.empty() ? path_ : path_ / file); }
    std::string write(const std::string& file, const Bytes& bytes) const {
        const std::filesystem::path path = path_ / file;
        std::filesystem::create_directories(path.parent_path());
        std::FILE* f = std::fopen(path.string().c_str(), "wb");
        CHECK(f != nullptr);
        if (f) { CHECK_EQ(bytes.empty() ? 0 : std::fwrite(bytes.data(), 1, bytes.size(), f), bytes.size()); std::fclose(f); }
        return text(path);
    }
    std::string write(const std::string& file, const std::string& contents) const { return write(file, Bytes(contents.begin(), contents.end())); }
private:
    static std::string text(const std::filesystem::path& path) { const auto t = path.generic_u8string(); return std::string(reinterpret_cast<const char*>(t.data()), t.size()); }
    std::filesystem::path path_;
};

inline std::unique_ptr<disc::Disc> open_disc(const std::string& path) {
    std::string error;
    std::unique_ptr<disc::Disc> d = disc::open(path, &error);
    if (!d) { std::printf("  %s\n", error.c_str()); CHECK(false); }
    return d;
}
// It has to be refused, and the message has to have the path and `says`.
inline void check_refused(const std::string& path, const char* says) {
    std::string error;
    const std::unique_ptr<disc::Disc> d = disc::open(path, &error);
    CHECK(!d);
    const bool right = error.find(path) != std::string::npos && error.find(says) != std::string::npos;
    if (!right) std::printf("  \"%s\" does not say \"%s\"\n", error.c_str(), says);
    CHECK(right);
}
inline Bytes data_of(disc::Disc& d, uint32_t sector) { Bytes b(2048); return d.read_data(sector, b.data()) ? b : Bytes(); }
inline Bytes raw_of(disc::Disc& d, uint32_t sector) { Bytes b(2352); return d.read_raw(sector, b.data()) ? b : Bytes(); }

}  // namespace disc_test
