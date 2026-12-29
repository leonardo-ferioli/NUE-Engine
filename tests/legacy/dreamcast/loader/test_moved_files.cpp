// The helper that moves a file system to where a disc has it (MovedFileSystem), and the loader's view of such a disc: a small image put together by hand here, moved, and its files followed by hand from the descriptor on.
// test_files.cpp does the same with the module `disc`.
#include "loader_files.hpp"
#include "loader_images.hpp"

using namespace loader_test;
namespace disc = nue::legacy::disc;

static void both(uint8_t* at, uint32_t v) { set_little(at, v); set_big(at + 4, v); }
static size_t entry(uint8_t* at, uint32_t block, uint32_t size, bool folder, const std::string& name) {
    const size_t length = (33 + name.size() + 1) / 2 * 2;
    at[0] = uint8_t(length);
    both(at + 2, block);
    both(at + 10, size);
    at[25] = folder ? 2 : 0;
    at[32] = uint8_t(name.size());
    std::memcpy(at + 33, name.data(), name.size());
    return length;
}
// Blocks: 16 descriptor, 18 and 19 path tables, 20 the root folder (two sectors), 22 DATA, 23 A.BIN in the root, 25 B.BIN in DATA.
static const Bytes kA = noise(3000, 61), kB = noise(100, 62);
static Bytes image_by_hand() {
    Bytes image(26 * 2048, 0);
    const auto at = [&](uint32_t block) { return image.data() + block * 2048; };
    std::memcpy(at(16), "\1CD001\1", 7);
    both(at(16) + 80, 26);
    both(at(16) + 132, 10 + 12);
    set_little(at(16) + 140, 18);
    set_big(at(16) + 148, 19);
    const std::string itself(1, '\0'), above(1, '\1');
    entry(at(16) + 156, 20, 4096, true, itself);
    for (const uint32_t table : {18u, 19u}) {
        uint8_t* p = at(table);
        p[0] = 1;
        (table == 18 ? set_little : set_big)(p + 2, 20);
        p[10] = 4;
        (table == 18 ? set_little : set_big)(p + 12, 22);
        std::memcpy(p + 18, "DATA", 4);
    }
    uint8_t* p = at(20);
    p += entry(p, 20, 4096, true, itself);
    p += entry(p, 20, 4096, true, above);
    entry(p, 22, 2048, true, "DATA");
    entry(at(21), 23, 3000, false, "A.BIN;1");                     // in the second sector of the folder
    p = at(22);
    p += entry(p, 22, 2048, true, itself);
    p += entry(p, 20, 4096, true, above);
    entry(p, 25, 100, false, "B.BIN;1");
    std::copy(kA.begin(), kA.end(), at(23));
    std::copy(kB.begin(), kB.end(), at(25));
    return image;
}

struct Found { uint32_t block = 0, size = 0; };
static Found place(const uint8_t* e) {
    const Found f{get_little(e + 2), get_little(e + 10)};
    CHECK(e[2] == e[9] && e[3] == e[8] && e[4] == e[7] && e[5] == e[6]);
    return f;
}
static Bytes contents(disc::Disc& view, const Found& f) {
    Bytes bytes(size_t(f.size + 2047) / 2048 * 2048);
    for (uint32_t i = 0; i < bytes.size() / 2048; ++i) CHECK(view.read_data(f.block + i, bytes.data() + i * 2048));
    bytes.resize(f.size);
    return bytes;
}
static Found look(const Bytes& folder, const std::string& name) {
    for (size_t i = 0; i < folder.size();) {
        if (!folder[i]) { i = (i / 2048 + 1) * 2048; continue; }
        if (std::string(folder.begin() + std::ptrdiff_t(i) + 33, folder.begin() + std::ptrdiff_t(i) + 33 + folder[i + 32]) == name) return place(folder.data() + i);
        i += folder[i];
    }
    std::printf("  no %s\n", name.c_str());
    CHECK(false);
    return {};
}

static void follow(const TestDisc& d, uint32_t first, uint32_t b_block) {
    const auto gd = d.open();
    CHECK(gd != nullptr);
    if (!gd) return;
    const auto view = dreamcast::boot_view(*gd);
    uint8_t s[2048];
    CHECK(view->read_data(16, s) && !std::memcmp(s, "\1CD001\1", 7));
    CHECK_EQ(get_little(s + 80), 26 + first);
    CHECK_EQ(get_little(s + 140), 18 + first);
    CHECK_EQ(uint32_t(s[148]) << 24 | uint32_t(s[149]) << 16 | uint32_t(s[150]) << 8 | s[151], 19 + first);
    CHECK_EQ(get_little(s + 144), 0u);                             // there is no second table
    const Found root = place(s + 156);
    CHECK_EQ(root.block, 20 + first);
    CHECK(view->read_data(18 + first, s) && get_little(s + 2) == 20 + first && get_little(s + 12) == 22 + first);
    CHECK(view->read_data(19 + first, s) && s[5] == uint8_t(20 + first) && s[15] == uint8_t(22 + first));
    const Bytes top = contents(*view, root);
    CHECK_EQ(look(top, std::string(1, '\0')).block, 20 + first);
    const Bytes data = contents(*view, look(top, "DATA"));
    CHECK_EQ(look(data, std::string(1, '\1')).block, 20 + first);
    CHECK(contents(*view, look(top, "A.BIN;1")) == kA);
    CHECK_EQ(look(data, "B.BIN;1").block, b_block);
    CHECK(contents(*view, look(data, "B.BIN;1")) == kB);
}
static Bytes with_boot_area(Bytes image) {
    const Bytes area = boot_area();
    std::copy(area.begin(), area.end(), image.begin());
    return image;
}

TEST_CASE(on_each_kind_of_disc) {
    follow(gd_rom(with_boot_area(MovedFileSystem(image_by_hand(), 45000).image())), 45000, 45025);
    follow(boot_cd(with_boot_area(MovedFileSystem(image_by_hand(), 11702).image())), 11702, 11727);
}

TEST_CASE(a_file_in_the_last_track) {
    MovedFileSystem files(image_by_hand(), 45000);
    CHECK(files.take_out("B.BIN", kLastTrack - 150) == kB);
    CHECK(files.image()[25 * 2048] == 0xEE && files.image()[25 * 2048 + 99] == 0xEE);
    follow(gd_rom(with_boot_area(files.image()), kB), 45000, kLastTrack - 150);
}

// Alone in a file, such a track is put where its file system says.
TEST_CASE(as_an_iso) {
    const Folder folder("moved");
    for (const uint32_t first : {45000u, 11702u, 0u}) {
        std::string error;
        const auto d = dreamcast::open_disc(folder.write("disc.iso", with_boot_area(MovedFileSystem(image_by_hand(), first).image())), &error);
        CHECK(d && d->boot_area() == first + 150);
        CHECK(d && (d->kind() == dreamcast::GdDisc::Kind::gd_rom) == (first == 45000));
        if (d) CHECK(contents(*dreamcast::boot_view(*d), {23 + first, 3000}) == kA);
    }
}

TEST_MAIN_BEGIN
    RUN(on_each_kind_of_disc);
    RUN(a_file_in_the_last_track);
    RUN(as_an_iso);
TEST_MAIN_END
