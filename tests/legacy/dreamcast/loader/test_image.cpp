// Files that say nothing about themselves: the data of one track, whose place on the disc is found from its file system or its sectors, and programs without a disc.
#include "loader_images.hpp"

#include "nue_legacy/dreamcast/loader/boot_info.hpp"
#include "nue_legacy/sh/program.hpp"

using namespace loader_test;
using dreamcast::GdDisc;

// A track with a description, a volume descriptor, and a root folder at sector `root`: as much of a file system as tells where the track lies.
static Bytes track_with_root(uint32_t first_block, uint32_t root, uint32_t sectors) {
    Bytes t = boot_area();
    t.resize(size_t(sectors) * 2048, 0);
    uint8_t* d = t.data() + 16 * 2048;
    std::memcpy(d, "\1CD001\1", 7);
    set_little(d + 158, first_block + root);
    uint8_t* r = t.data() + size_t(root) * 2048;
    r[0] = 34;
    set_little(r + 2, first_block + root);
    set_little(r + 10, 2048);
    r[25] = 2;
    r[32] = 1;
    return t;
}
static Bytes raw_track(const Bytes& bytes, uint32_t first, uint8_t mode, uint32_t sector_bytes) { return stored_track(data(first, bytes, 1, mode), sector_bytes); }

TEST_CASE(where_a_track_lies) {
    const Folder folder("image");
    std::string error;
    const auto check = [&](const std::string& name, const Bytes& file, GdDisc::Kind kind, uint32_t first, uint32_t sectors) {
        const auto disc = dreamcast::open_disc(folder.write(name, file), &error);
        CHECK(disc != nullptr);
        if (!disc) { std::printf("  %s\n", error.c_str()); return; }
        CHECK(disc->kind() == kind);
        CHECK_EQ(disc->boot_area(), first);
        CHECK_EQ(disc->tracks().size(), size_t(1));
        CHECK_EQ(disc->tracks()[0].first, first);
        CHECK_EQ(disc->tracks()[0].end, first + sectors);
        CHECK(disc->tracks()[0].high_density);
        dreamcast::BootInfo info;
        CHECK(dreamcast::read_boot_info(*disc, &info, &error));
    };
    const Bytes third = track_with_root(45000, 20, 60), cd = track_with_root(11702, 20, 60), plain = track_with_root(0, 20, 60), late = track_with_root(11702, 5000, 5010);
    check("third.iso", third, GdDisc::Kind::gd_rom, 45150, 60);
    check("third.bin", raw_track(third, 45150, 1, 2352), GdDisc::Kind::gd_rom, 45150, 60);
    check("cd.iso", cd, GdDisc::Kind::cd_rom, 11852, 60);
    check("cd2.bin", raw_track(cd, 11852, 2, 2352), GdDisc::Kind::cd_rom, 11852, 60);
    check("cd2.img", raw_track(cd, 11852, 2, 2448), GdDisc::Kind::cd_rom, 11852, 60);
    check("cd3.bin", raw_track(cd, 11852, 2, 2336), GdDisc::Kind::cd_rom, 11852, 60);
    check("plain.iso", plain, GdDisc::Kind::cd_rom, 150, 60);
    check("late.iso", late, GdDisc::Kind::cd_rom, 11852, 5010);
    // The sectors count from another place than the file system, which is the one that its files are found by.
    check("moved.bin", raw_track(cd, 150, 1, 2352), GdDisc::Kind::cd_rom, 11852, 60);
    // Only a description: the sectors say where it is.
    check("bare.bin", raw_track(boot_area(), 45150, 1, 2352), GdDisc::Kind::gd_rom, 45150, 16);
    check("bare.iso", boot_area(), GdDisc::Kind::cd_rom, 150, 16);
}

TEST_CASE(a_program_without_a_disc) {
    const Folder folder("program");
    std::string error;
    for (const size_t size : {size_t(1), size_t(2048), size_t(70001)}) {
        const Bytes program = noise(size, 31);
        const auto disc = dreamcast::open_disc(folder.write("hello.bin", program), &error);
        CHECK(disc && disc->kind() == GdDisc::Kind::gd_rom);
        if (!disc) return;
        dreamcast::BootInfo info;
        CHECK(dreamcast::read_boot_info(*disc, &info, &error));
        CHECK_STR(info.boot_file.c_str(), "1ST_READ.BIN");
        CHECK_STR(info.title.c_str(), "hello");
        CHECK(info.checksum_right && !info.windows_ce && info.japan && info.usa && info.europe);
        CHECK_EQ(disc->tracks().size(), size_t(3));
        CHECK(!disc->tracks()[1].control && disc->tracks()[2].first == 45150 && disc->tracks()[2].end == 549300);
        // The way to the file, by hand: descriptor, root folder, the entry behind the two that every folder has.
        uint8_t s[2048];
        CHECK(disc->read_data(45150 + 16, s) && !std::memcmp(s, "\1CD001\1", 7));
        const uint32_t root = get_little(s + 158);
        CHECK(s[161] == s[162] && s[160] == s[163] && s[159] == s[164] && s[158] == s[165]);       // the number twice, in both orders
        CHECK(disc->read_data(45150 + 17, s) && !std::memcmp(s, "\xFF" "CD001\1", 7));
        CHECK(disc->read_data(root + 150, s) && s[0] == 34 && s[34] == 34 && get_little(s + 2) == root);
        const uint8_t* entry = s + 68;
        CHECK(entry[0] == 48 && entry[25] == 0 && entry[32] == 14 && !std::memcmp(entry + 33, "1ST_READ.BIN;1", 14));
        CHECK_EQ(get_little(entry + 10), uint32_t(size));
        const uint32_t block = get_little(entry + 2);
        Bytes read;
        for (uint32_t i = 0; i < (size + 2047) / 2048; ++i) { CHECK(disc->read_data(block + 150 + i, s)); read.insert(read.end(), s, s + 2048); }
        read.resize(size);
        CHECK(read == program);
    }
}

TEST_CASE(what_is_none_of_these) {
    const Folder folder("none");
    std::string error;
    const auto refused = [&](const std::string& name, const Bytes& bytes, const char* why) {
        error.clear();
        CHECK(!dreamcast::open_disc(folder.write(name, bytes), &error));
        CHECK(contains(error, why));
        CHECK(contains(error, name.c_str()));
    };
    refused("empty.bin", {}, "empty");
    refused("noise.iso", noise(100000, 1), "neither");
    refused("elf.bin", Bytes{0x7F, 'E', 'L', 'F', 1, 1, 1}, "objcopy");
    refused("disc.chd", Bytes{'M', 'C', 'o', 'm', 'p', 'r', 'H', 'D', 0, 0}, "chd");
    refused("long.bin", Bytes((16 << 20) - 0x10000 + 1, 1), "too long");
    CHECK(!dreamcast::open_disc(folder.name("nothing.gdi"), &error) && contains(error, "opened"));
    CHECK(!dreamcast::open_disc(folder.name(""), &error));         // a folder
    CHECK(!dreamcast::open_disc("", &error));
    CHECK(!dreamcast::open_disc(folder.name("nothing.gdi")));      // nobody asks why
}

TEST_MAIN_BEGIN
    RUN(where_a_track_lies);
    RUN(a_program_without_a_disc);
    RUN(what_is_none_of_these);
TEST_MAIN_END
