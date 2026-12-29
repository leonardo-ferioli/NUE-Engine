// The description of a disc: every field, the checksum, Windows CE, and descriptions that are none. Fields and bits are those of KallistiOS's makeip and of the community's notes about IP.BIN.
#include "loader_disc.hpp"

#include "nue_legacy/dreamcast/loader/boot_info.hpp"

using namespace loader_test;
using dreamcast::BootInfo;

TEST_CASE(checksum) {
    // The check value that the lists of CRCs give for this one (CRC-16/IBM-3740).
    const uint8_t digits[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK_EQ(description_checksum(digits, 9), 0x29B1);
    const Bytes area = boot_area();
    CHECK_EQ(dreamcast::boot_info_checksum(area.data()), description_checksum(area.data() + 0x40, 16));
}

TEST_CASE(fields) {
    Description d;
    d.device = "GD-ROM2/3";
    d.areas = "J E";
    d.peripherals = "7FFFFF1";
    const Bytes area = boot_area(d);
    BootInfo info;
    std::string error;
    CHECK(dreamcast::parse_boot_info(area.data(), area.size(), &info, &error));
    CHECK_STR(info.hardware.c_str(), "SEGA SEGAKATANA");
    CHECK_STR(info.maker.c_str(), "SEGA ENTERPRISES");
    CHECK_STR(info.medium.c_str(), "GD-ROM");
    CHECK(info.disc == 2 && info.discs == 3);
    CHECK(info.checksum_right);
    CHECK(info.japan && !info.usa && info.europe);
    CHECK_STR(info.areas.c_str(), "J E");
    CHECK_EQ(info.peripherals, 0x7FFFFF1u);
    CHECK_STR(info.product.c_str(), "T-00000N");
    CHECK_STR(info.version.c_str(), "V1.002");
    CHECK_STR(info.date.c_str(), "20001127");
    CHECK_STR(info.boot_file.c_str(), "1ST_READ.BIN");
    CHECK_STR(info.company.c_str(), "NOBODY");
    CHECK_STR(info.title.c_str(), "A DISC OF THE TESTS");
}

TEST_CASE(peripherals) {
    BootInfo info;
    CHECK(dreamcast::parse_boot_info(boot_area().data(), 256, &info));
    // E000F10: what KallistiOS gives a program of its own.
    using namespace dreamcast;
    CHECK_EQ(info.peripherals, uint32_t(kSupportsVga | kSupportsOther | kSupportsVibration | kSupportsMicrophone | kSupportsMemory | kSupportsGun | kSupportsKeyboard | kSupportsMouse));
    CHECK(!info.windows_ce);
}

TEST_CASE(other_media) {
    Description d;
    d.device = "CD-ROM1/1";
    BootInfo info;
    CHECK(dreamcast::parse_boot_info(boot_area(d).data(), 256, &info));
    CHECK_STR(info.medium.c_str(), "CD-ROM");
    d.device = "MIL CD";                                           // without a number
    CHECK(dreamcast::parse_boot_info(boot_area(d).data(), 256, &info));
    CHECK_STR(info.medium.c_str(), "MIL CD");
    CHECK(info.disc == 1 && info.discs == 1);
}

TEST_CASE(windows_ce) {
    BootInfo info;
    Description d;
    d.peripherals = "E000F11";
    CHECK(dreamcast::parse_boot_info(boot_area(d).data(), 256, &info) && info.windows_ce);
    d.peripherals = "E000F10";
    d.boot_file = "0WINCEOS.BIN";
    CHECK(dreamcast::parse_boot_info(boot_area(d).data(), 256, &info) && info.windows_ce);
}

TEST_CASE(damaged) {
    BootInfo info;
    std::string error;
    Bytes area = boot_area();
    CHECK(!dreamcast::parse_boot_info(area.data(), 255, &info, &error));
    CHECK(contains(error, "256"));
    area[0x20] = 'X';                                              // no digit
    CHECK(dreamcast::parse_boot_info(area.data(), 256, &info, &error) && !info.checksum_right);
    area = boot_area();
    area[0x45] ^= 1;                                               // another product than the checksum's
    CHECK(dreamcast::parse_boot_info(area.data(), 256, &info, &error) && !info.checksum_right);
    std::memset(area.data() + 0x60, 0, 16);
    CHECK(dreamcast::parse_boot_info(area.data(), 256, &info, &error) && info.boot_file.empty());
    area[3] = 'O';
    CHECK(!dreamcast::parse_boot_info(area.data(), 256, &info, &error));
    CHECK(contains(error, "description"));

    CHECK(dreamcast::read_boot_info(*gd_rom(boot_area()).open(), &info, &error));
    CHECK(!dreamcast::read_boot_info(*gd_rom(noise(20 * 2048, 1)).open(), &info, &error));
    CHECK(contains(error, "description"));
    TestDisc audio;
    audio.gd_rom = false;
    audio.tracks.push_back(sound(150, 20, 1));
    const auto disc = audio.open(&error);
    CHECK(disc && disc->kind() == dreamcast::GdDisc::Kind::cd_audio && !disc->boot_area());
    CHECK(disc && !dreamcast::read_boot_info(*disc, &info, &error));
    CHECK(contains(error, "sound"));
}

TEST_MAIN_BEGIN
    RUN(checksum);
    RUN(fields);
    RUN(peripherals);
    RUN(other_media);
    RUN(windows_ce);
    RUN(damaged);
TEST_MAIN_END
