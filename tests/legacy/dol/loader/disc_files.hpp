// A disc for tests: its bytes as one image, and taken apart in a folder of the host.
#pragma once
#include "nue_legacy/dol/loader/disc.hpp"
#include "writers.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace nue::legacy::dol::test {

// A folder that goes when the test does.
class TemporaryFolder {
public:
    explicit TemporaryFolder(const char* name) : path_(std::filesystem::temp_directory_path() / name) {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
        std::filesystem::create_directories(path_);
    }
    ~TemporaryFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }
    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;
    std::string name() const { return path_.string(); }
    std::string name(const std::string& file) const { return (path_ / file).string(); }
    void write(const std::string& file, const Bytes& bytes) const {
        const std::filesystem::path to = path_ / file;
        std::filesystem::create_directories(to.parent_path());
        std::ofstream(to, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    }
    void remove(const std::string& file) const { std::filesystem::remove_all(path_ / file); }
private:
    std::filesystem::path path_;
};

inline Bytes pattern(size_t size, uint32_t seed) {
    Bytes b(size);
    uint32_t v = seed * 2654435761u + 1;
    for (uint8_t& c : b) {
        v = v * 1664525u + 1013904223u;
        c = uint8_t(v >> 24);
    }
    return b;
}

struct DiscFile { std::string path, host; uint32_t offset; Bytes bytes; };          // `host`: what it is called in the folder

struct TestDisc {
    static constexpr uint32_t kDol = 0x3000, kFst = 0x4000;
    bool wii = false;
    Bytes boot = Bytes(0x440), bi2 = pattern(0x2000, 1), loader = pattern(0x123, 2), dol;
    std::vector<FstEntry> table;
    std::vector<DiscFile> files;                                                     // in the order of the table

    explicit TestDisc(bool of_wii = false) : wii(of_wii) {
        DolFile d;
        d.text.push_back({0x80003100, pattern(0x200, 3)});
        d.entry = 0x80003100;
        dol = d.write();
        std::memcpy(boot.data(), "GTST01", 6);
        boot[6] = 1;
        boot[7] = 2;
        boot[8] = 1;
        boot[9] = 10;
        put32(boot, wii ? 0x18 : 0x1C, wii ? 0x5D1C9EA3 : 0xC2339F3D);
        std::memcpy(boot.data() + 0x20, "A disc for tests", 16);
        table = {{true, "", 0, 0, 0, 6}, {true, "data", 0, 0, 0, 4}, {false, "one.bin", 0x10000, 0x9001, 1, 3}, {false, "two.bin", 0x20000, 0x40, 1, 4}, {false, "opening.bnr", 0x28000, 0x1960, 0, 5},
                 {false, "zero.txt", 0x2A000, 0, 0, 6}};
        files = {{"data/one.bin", "Data/ONE.bin", 0x10000, pattern(0x9001, 10)}, {"data/two.bin", "Data/two.BIN", 0x20000, pattern(0x40, 11)}, {"opening.bnr", "opening.bnr", 0x28000, pattern(0x1960, 12)},
                 {"zero.txt", "zero.txt", 0x2A000, {}}};
        const uint32_t size = uint32_t(fst().size()), shift = this->shift();
        put32(boot, 0x420, kDol >> shift);
        put32(boot, 0x424, kFst >> shift);
        put32(boot, 0x428, size >> shift);
        put32(boot, 0x42C, (size + 0x100) >> shift);
    }
    unsigned shift() const { return wii ? 2 : 0; }
    Bytes fst() const { return write_fst(table, shift()); }
    // Every byte where the drive finds it, up to the end of the last file.
    Bytes image() const {
        Bytes all(0x2A000);
        const auto put = [&](size_t at, const Bytes& bytes) {
            if (all.size() < at + bytes.size()) all.resize(at + bytes.size());
            std::copy(bytes.begin(), bytes.end(), all.begin() + std::ptrdiff_t(at));
        };
        put(0, boot);
        put(0x440, bi2);
        put(0x2440, loader);
        put(kDol, dol);
        put(kFst, fst());
        for (const DiscFile& f : files) put(f.offset, f.bytes);
        return all;
    }
    void extract(const TemporaryFolder& to, bool with_table = true) const {
        to.write("sys/boot.bin", boot);
        to.write("sys/bi2.bin", bi2);
        to.write("sys/apploader.img", loader);
        to.write("sys/main.dol", dol);
        if (with_table) to.write("sys/fst.bin", fst());
        for (const DiscFile& f : files) to.write("files/" + f.host, f.bytes);
    }
};

inline Bytes read(Disc& disc, uint64_t offset, size_t size, bool* done = nullptr) {
    Bytes b(size, 0xEE);
    const bool ok = disc.read(offset, b);
    if (done) *done = ok;
    else if (!ok) std::printf("  reading %zX bytes at %llX failed\n", size, static_cast<unsigned long long>(offset));
    return b;
}
inline bool same(std::span<const uint8_t> a, const Bytes& b) { return std::equal(a.begin(), a.end(), b.begin(), b.end()); }
// The file of this name, by way of the table the game has in memory.
inline bool holds(Disc& disc, unsigned shift, const char* path, const Bytes& bytes) {
    std::vector<FstEntry> table;
    if (!parse_fst(disc.fst(), shift, table, nullptr)) return std::printf("  the table is damaged\n"), false;
    const int32_t n = find_entry(table, path);
    if (n < 0 || table[size_t(n)].directory || table[size_t(n)].size != bytes.size()) return std::printf("  %s: entry %d\n", path, n), false;
    if (read(disc, table[size_t(n)].offset, bytes.size()) == bytes) return true;
    return std::printf("  %s has other bytes\n", path), false;
}

}  // namespace nue::legacy::dol::test
