// A disc with files and a program, for the tests of the loader and of whole programs:
//
//   loader_test::DiscWriter w;
//   w.add("1ST_READ.BIN", program);
//   w.add("DATA/LEVEL.BIN", level);
//   auto disc = w.gd_rom().open();                      as the drive reads it; or loader_images.hpp to write it as files
//
// The file system is disc::ImageBuilder's (module `disc`), moved to where the track lies: on a disc of this console blocks count from the start of the disc, not of the track.
#pragma once

#include "loader_disc.hpp"
#include "nue_legacy/disc/iso9660.hpp"

namespace loader_test {

// Goes through every place of an ISO 9660 image (ECMA-119) that holds a block's number, and puts another one there. `image` begins with block 0; every block of it becomes `first` + block.
class MovedFileSystem {
public:
    MovedFileSystem(Bytes image, uint32_t first) : image_(std::move(image)), first_(first) {
        uint8_t* descriptor = at(16);
        CHECK(!std::memcmp(descriptor, "\1CD001", 6));
        both(descriptor + 80, uint32_t(image_.size() / 2048) + first_);
        const uint32_t paths = get_little(descriptor + 132);
        for (const int place : {140, 144}) if (const uint32_t block = get_little(descriptor + place)) { move_paths(block, paths, false); set_little(descriptor + place, block + first_); }
        for (const int place : {148, 152}) if (const uint32_t block = get_big(descriptor + place)) { move_paths(block, paths, true); set_big(descriptor + place, block + first_); }
        const uint32_t root = get_little(descriptor + 158), size = get_little(descriptor + 166);
        both(descriptor + 158, root + first_);
        move_folder(root, size);
    }

    // Takes the bytes of a file out of here and lets the file begin at another block. Nothing useful stays where they were.
    Bytes take_out(const std::string& name, uint32_t block) {
        for (const Entry& e : entries_) {
            if (e.name != name) continue;
            uint8_t* place = image_.data() + e.place;
            const size_t begin = size_t(get_little(place + 2) - first_) * 2048, size = get_little(place + 10);
            Bytes bytes(image_.begin() + std::ptrdiff_t(begin), image_.begin() + std::ptrdiff_t(begin + size));
            std::fill_n(image_.begin() + std::ptrdiff_t(begin), size, uint8_t(0xEE));
            both(place + 2, block);
            return bytes;
        }
        std::printf("  the test's disc has no file %s\n", name.c_str());
        CHECK(false);
        return {};
    }
    const Bytes& image() const { return image_; }

private:
    struct Entry { std::string name; size_t place; };              // without its version; where its entry is
    uint8_t* at(uint32_t block) { return image_.data() + size_t(block) * 2048; }
    static uint32_t get_big(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
    static void both(uint8_t* p, uint32_t v) { set_little(p, v); set_big(p + 4, v); }

    void move_paths(uint32_t block, uint32_t size, bool big) {
        uint8_t* p = at(block);
        for (uint32_t i = 0; i + 8 <= size && p[i]; i += 8u + p[i] + p[i] % 2u) {
            if (big) set_big(p + i + 2, get_big(p + i + 2) + first_);
            else set_little(p + i + 2, get_little(p + i + 2) + first_);
        }
    }
    void move_folder(uint32_t block, uint32_t size) {
        uint8_t* p = at(block);
        for (uint32_t i = 0; i < size;) {
            const uint32_t length = p[i];
            if (!length) { i = (i / 2048 + 1) * 2048; continue; }  // entries do not cross sectors
            uint8_t* e = p + i;
            const uint32_t child = get_little(e + 2), bytes = get_little(e + 10);
            const bool folder = (e[25] & 2) != 0, itself = e[32] == 1 && e[33] <= 1;
            std::string name(reinterpret_cast<const char*>(e + 33), e[32]);
            if (name.find(';') != std::string::npos) name.resize(name.find(';'));
            both(e + 2, child + first_);
            if (!itself) entries_.push_back({name, size_t(e - image_.data())});
            if (folder && !itself) move_folder(child, bytes);
            i += length;
        }
    }

    Bytes image_;
    uint32_t first_;
    std::vector<Entry> entries_;
};

class DiscWriter {
public:
    Description description;

    void add(const std::string& path, Bytes bytes) { builder_.add(path, std::move(bytes)); }
    // With one of these the GD-ROM has five tracks, and the file lies in the last one, behind a track of sound: as discs with sound tracks have most of their files.
    void add_last(const std::string& path, Bytes bytes) { last_.push_back(path); builder_.add(path, std::move(bytes)); }

    // The track with the program, that begins at logical block `first`; and with add_last(), what lies from frame kLastTrack on.
    Bytes track(uint32_t first, Bytes* last = nullptr) const {
        MovedFileSystem files(builder_.build("NUE_TEST"), first);
        if (last) for (const std::string& path : last_) {
            const Bytes bytes = files.take_out(path.substr(path.find_last_of('/') + 1), kLastTrack - 150 + uint32_t(last->size() / 2048));
            loader_test::add(*last, bytes);
            last->resize((last->size() + 2047) / 2048 * 2048, 0);
        }
        Bytes image = files.image();
        const Bytes area = boot_area(description);
        std::copy(area.begin(), area.end(), image.begin());
        return image;
    }
    TestDisc gd_rom() const {
        Bytes last;
        Bytes third = track(45000, &last);
        return loader_test::gd_rom(std::move(third), std::move(last));
    }
    // Whoever wants a CD as the console boots it adds the boot file scrambled.
    TestDisc boot_cd() const { return loader_test::boot_cd(track(kCdData - 150)); }

private:
    nue::legacy::disc::ImageBuilder builder_;
    std::vector<std::string> last_;
};

}  // namespace loader_test
