// Files and the program from whole discs: the same boot file out of every kind of image, scrambled on a CD, files in the last track, and discs that are refused. The file system is written by disc::ImageBuilder and moved to
// where its track lies (loader_files.hpp), and read by disc::FileSystem through the loader's view.
#include "loader_files.hpp"
#include "loader_images.hpp"

#include "nue_legacy/dreamcast/loader/program.hpp"

using namespace loader_test;
namespace disc = nue::legacy::disc;
namespace sh = nue::legacy::sh;
using dreamcast::BootFile;

static const Bytes& program() {
    static const Bytes b = noise(50001, 41);
    return b;
}
static DiscWriter writer(bool cd) {
    DiscWriter w;
    w.add("README.TXT", noise(100, 42));
    w.add("1ST_READ.BIN", cd ? scramble(program()) : program());
    w.add("DATA/LEVEL1.BIN", noise(5000, 43));
    w.add("DATA/EMPTY.BIN", {});
    return w;
}
static void same_program(const std::unique_ptr<dreamcast::GdDisc>& d, const std::string& error, bool cd, const char* what) {
    CHECK(d != nullptr);
    if (!d) { std::printf("  %s: %s\n", what, error.c_str()); return; }
    BootFile f;
    std::string wrong;
    CHECK(dreamcast::read_boot_file(*d, &f, &wrong));
    if (!wrong.empty()) std::printf("  %s: %s\n", what, wrong.c_str());
    CHECK(f.bytes == program());
    CHECK(f.hash == sh::code_hash(program().data(), uint32_t(program().size())));
    CHECK_EQ(f.was_scrambled, cd);
    CHECK_STR(f.name.c_str(), "1ST_READ.BIN");
    const auto view = dreamcast::boot_view(*d);
    disc::FileSystem files;
    CHECK(files.mount(*view, &wrong));
    Bytes level;
    CHECK(files.read_all("data/level1.bin", &level) && level == noise(5000, 43));
}

TEST_CASE(from_every_image) {
    const Folder folder("files");
    std::string error;
    const TestDisc gd = writer(false).gd_rom(), cd = writer(true).boot_cd();
    same_program(gd.open(&error), error, false, "a GD-ROM in memory");
    same_program(cd.open(&error), error, true, "a CD in memory");
    for (const uint32_t bytes : {2048u, 2352u}) {
        same_program(dreamcast::open_disc(write_gdi(folder, gd, bytes), &error), error, false, "a .gdi");
        same_program(dreamcast::open_disc(write_cue(folder, gd, bytes, "gd"), &error), error, false, "a .cue of a GD-ROM");
    }
    for (const uint32_t bytes : {2048u, 2336u, 2352u}) {
        same_program(dreamcast::open_disc(write_cue(folder, cd, bytes, "cd"), &error), error, true, "a .cue of a CD");
        for (const uint32_t version : {0x80000004u, 0x80000005u, 0x80000006u}) same_program(dreamcast::open_disc(folder.write("cd.cdi", cdi_image(cd, version, 29, true, bytes)), &error), error, true, "a .cdi");
    }
    same_program(dreamcast::open_disc(folder.write("gd.iso", gd.tracks[2].bytes), &error), error, false, "an .iso of the third track");
    same_program(dreamcast::open_disc(folder.write("cd.iso", cd.tracks[1].bytes), &error), error, true, "an .iso of a CD's second session");
    same_program(dreamcast::open_disc(folder.write("cd.bin", stored_track(cd.tracks[1], 2352)), &error), error, true, "a .bin of a CD's second session");
}

TEST_CASE(in_the_last_track) {
    DiscWriter w;
    const Bytes far_away = noise(30000, 44), last = noise(2048, 45);
    w.add("DATA/HERE.BIN", noise(4000, 46));
    w.add_last("1ST_READ.BIN", program());
    w.add_last("DATA/THERE.BIN", far_away);
    w.add_last("END.BIN", last);
    const TestDisc d = w.gd_rom();
    CHECK_EQ(d.tracks.size(), size_t(5));
    const Folder folder("last");
    std::string error;
    for (const int kind : {0, 1, 2}) {
        const auto gd = kind == 0 ? d.open(&error) : dreamcast::open_disc(kind == 1 ? write_gdi(folder, d, 2352) : write_cue(folder, d, 2352), &error);
        CHECK(gd != nullptr);
        if (!gd) return;
        BootFile f;
        CHECK(dreamcast::read_boot_file(*gd, &f, &error) && f.bytes == program());
        const auto view = dreamcast::boot_view(*gd);
        disc::FileSystem files;
        CHECK(files.mount(*view, &error));
        disc::File file;
        CHECK(files.find("DATA/THERE.BIN", &file) && file.sector >= kLastTrack - 150);
        Bytes bytes;
        CHECK(files.read_all("DATA/THERE.BIN", &bytes) && bytes == far_away);
        CHECK(files.read_all("END.BIN", &bytes) && bytes == last);
        CHECK(files.read_all("DATA/HERE.BIN", &bytes) && bytes == noise(4000, 46));
    }
}

TEST_CASE(a_program_and_its_files) {
    const auto d = writer(false).gd_rom().open();
    dreamcast::ProgramOptions options;
    options.files.push_back({"DATA/LEVEL1.BIN", 0x8C400000});
    std::string error;
    auto p = dreamcast::make_program(*d, options, &error);
    CHECK(p.has_value());
    if (!p) { std::printf("  %s\n", error.c_str()); return; }
    CHECK_STR(p->name.c_str(), "A DISC OF THE TESTS");
    CHECK(p->sections.size() == 2 && p->sections[0].bytes == program() && p->sections[1].bytes == noise(5000, 43) && p->sections[1].address == 0x8C400000);
    options.name = "game";
    p = dreamcast::make_program(*d, options, &error);
    CHECK(p && p->name == "game");
    options.files.push_back({"DATA/NONE.BIN", 0x8C400000});
    CHECK(!dreamcast::make_program(*d, options, &error) && contains(error, "DATA/NONE.BIN"));
    options.files.back() = {"DATA/LEVEL1.BIN", 0x8CFFFF00, "again"};
    CHECK(!dreamcast::make_program(*d, options, &error) && contains(error, "does not fit"));

    Bytes memory(16 << 20, 0x55);
    dreamcast::LoadCheck check;
    check.hash = sh::code_hash(program().data(), uint32_t(program().size()));
    dreamcast::Loaded loaded;
    CHECK(dreamcast::load(*d, memory.data(), check, &loaded, &error));
    CHECK(loaded.entry == 0x8C010000 && loaded.bytes == program().size() && std::equal(program().begin(), program().end(), memory.begin() + 0x10000));
    CHECK(!std::memcmp(memory.data() + 0x8000, "SEGA SEGAKATANA", 15));
    check.hash ^= 1;
    CHECK(!dreamcast::load(*d, memory.data(), check, nullptr, &error));

    // A program without a disc, which is put on one.
    const Folder folder("flat");
    const auto flat = dreamcast::open_disc(folder.write("hello.bin", program()), &error);
    BootFile f;
    CHECK(flat && dreamcast::read_boot_file(*flat, &f, &error) && f.bytes == program() && f.info.title == "hello");
}

TEST_CASE(what_is_refused) {
    std::string error;
    BootFile f;
    const auto refused = [&](const std::unique_ptr<dreamcast::GdDisc>& d, const char* why) {
        error.clear();
        CHECK(d && !dreamcast::read_boot_file(*d, &f, &error));
        CHECK(contains(error, why));
        CHECK(d && !dreamcast::make_program(*d));
        Bytes memory(16 << 20, 0x55);
        CHECK(d && !dreamcast::load(*d, memory.data()));
        CHECK(std::all_of(memory.begin(), memory.end(), [](uint8_t b) { return b == 0x55; }));
    };
    DiscWriter w = writer(false);
    w.description.peripherals = "E000F11";
    refused(w.gd_rom().open(), "Windows CE");
    w = writer(false);
    w.description.boot_file = "0WINCEOS.BIN";
    refused(w.gd_rom().open(), "Windows CE");
    w.description.boot_file = "2ND_READ.BIN";
    refused(w.gd_rom().open(), "2ND_READ.BIN");
    w.description.boot_file = "";
    refused(w.gd_rom().open(), "names no boot file");
    w.description.boot_file = "1st_read.bin";                      // capitals do not matter
    CHECK(dreamcast::read_boot_file(*w.gd_rom().open(), &f, &error) && f.bytes == program());
    refused(gd_rom(boot_area()).open(), "file system");
    refused(gd_rom(noise(50 * 2048, 1)).open(), "description");
    // Cut off inside the boot file, or before it.
    TestDisc cut = writer(false).gd_rom();
    Bytes& third = cut.tracks[2].bytes;
    const auto at = std::search(third.begin(), third.end(), program().begin(), program().begin() + 64);
    CHECK(at != third.end());
    third.resize(size_t(at - third.begin()) + 10 * 2048);
    refused(cut.open(), "1ST_READ.BIN");
}

TEST_MAIN_BEGIN
    RUN(from_every_image);
    RUN(in_the_last_track);
    RUN(a_program_and_its_files);
    RUN(what_is_refused);
TEST_MAIN_END
