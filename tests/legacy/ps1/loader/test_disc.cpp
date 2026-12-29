// From a disc to its program: the discs are written here (disc::ImageBuilder), and what must be found on them is what was put there.
#include "nue_legacy/ps1/loader/boot.hpp"

#include "loader_support.hpp"
#include "nue_test.h"

#include <memory>

using namespace nue::legacy;
using namespace nue::legacy::ps1;

namespace {
struct Inserted {
    std::unique_ptr<disc::Disc> image;
    disc::FileSystem files;
    explicit Inserted(const disc::ImageBuilder& b) : image(disc::from_memory(b.build("TEST"), disc::kDataBytes)) {
        std::string error;
        CHECK(image && files.mount(*image, &error));
    }
};
}  // namespace

TEST_CASE(the_file_that_system_cnf_names) {
    ExeFields f;
    f.size = 0x1800;
    const std::vector<uint8_t> exe = make_exe(f);
    disc::ImageBuilder b;
    b.add("SYSTEM.CNF", bytes_of("BOOT = cdrom:\\EXE\\slus_123.45;1 fast\r\nTCB = 6\r\nEVENT = 30\r\nSTACK = 801FFFF0\r\n"));
    b.add("PSX.EXE", make_exe({}));
    b.add("EXE/SLUS_123.45", exe);
    Inserted d(b);
    BootFile boot;
    std::string error;
    CHECK(read_boot_file(d.files, &boot, &error));
    CHECK_STR(error.c_str(), "");
    CHECK_STR(boot.path.c_str(), "EXE/slus_123.45;1");
    CHECK_STR(boot.cnf.argument.c_str(), "fast");
    CHECK(boot.cnf.threads == 6 && boot.cnf.events == 0x30 && boot.cnf.stack == 0x801FFFF0);
    CHECK(boot.bytes == exe);
    Exe parsed;
    CHECK(parse_exe(boot.bytes, &parsed, &error) && parsed.size == 0x1800);
}

TEST_CASE(a_disc_without_system_cnf) {
    const std::vector<uint8_t> exe = make_exe({});
    disc::ImageBuilder b;
    b.add("PSX.EXE", exe);
    Inserted d(b);
    BootFile boot;
    std::string error;
    CHECK(read_boot_file(d.files, &boot, &error));
    CHECK_STR(boot.path.c_str(), "PSX.EXE;1");
    CHECK(boot.cnf.threads == 4 && boot.cnf.events == 16 && boot.cnf.stack == 0x801FFF00 && boot.cnf.argument.empty());
    CHECK(boot.bytes == exe);
}

TEST_CASE(nothing_to_start) {
    std::string error;
    BootFile boot;
    boot.path = "untouched";
    disc::ImageBuilder b;
    b.add("SYSTEM.CNF", bytes_of("BOOT = cdrom:\\GONE.EXE;1\r\n"));
    b.add("PSX.EXE", make_exe({}));
    Inserted d(b);
    CHECK(!read_boot_file(d.files, &boot, &error));
    CHECK(error.find("GONE.EXE;1, which is not on the disc") != std::string::npos);
    CHECK_STR(boot.path.c_str(), "untouched");

    disc::ImageBuilder music;
    music.add("README.TXT", bytes_of("no program"));
    Inserted e(music);
    CHECK(!read_boot_file(e.files, &boot, &error));
    CHECK(error.find("no SYSTEM.CNF") != std::string::npos);

    disc::ImageBuilder folder;                                               // the name of a folder
    folder.add("SYSTEM.CNF", bytes_of("BOOT = cdrom:\\EXE\r\n"));
    folder.add("EXE/A.EXE", make_exe({}));
    Inserted g(folder);
    CHECK(!read_boot_file(g.files, &boot, &error));
}

TEST_MAIN_BEGIN
RUN(the_file_that_system_cnf_names);
RUN(a_disc_without_system_cnf);
RUN(nothing_to_start);
TEST_MAIN_END
