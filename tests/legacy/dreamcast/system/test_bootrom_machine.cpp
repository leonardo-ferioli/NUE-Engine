// The boot ROM in the console's machine, called as programs call it: through the vectors in low memory, with the number of the function where each of them wants it. And a program that knows nothing but the ROM reads a file.
#include "bootrom_code.hpp"
#include "gdrom_disc.hpp"
#include "holly_support.hpp"

#include "bootrom/disc_services.hpp"
#include "bootrom/work_area.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using namespace nue::legacy::dreamcast::system::bootrom;
using nue::legacy::dreamcast::system::BootRom;
using nue::legacy::dreamcast::system::BootRomExit;

namespace {

constexpr uint32_t kInformationVector = 0x8C0000B0, kFontVector = 0x8C0000B4, kFlashVector = 0x8C0000B8, kDiscVector = 0x8C0000BC, kInsideVector = 0x8C0000C0, kSystemVector = 0x8C0000E0;
constexpr uint32_t kFile = 0x8C100000;

struct Whole {
    explicit Whole(bool instant = false) : disc(gd_rom()), drive(*console.unit, times(instant)), rom(drive, flash) {
        drive.set_disc(&disc);
        rom.install(*console.unit);
        console.add(kRomPrograms);
    }
    static system::GdDriveSettings times(bool instant) {
        system::GdDriveSettings s = round_times();
        s.instant = instant;
        return s;
    }
    Console console;
    system::Flash flash;
    TestDisc disc;
    system::GdDrive drive;
    BootRom rom;

    Machine* operator->() { return console.unit.get(); }
    uint32_t word(uint32_t address) { return console.word(address); }
    void words(uint32_t address, const std::vector<uint32_t>& values) { for (size_t i = 0; i < values.size(); ++i) console.word(address + 4 * uint32_t(i), values[i]); }
    std::vector<uint8_t> memory(uint32_t address, size_t count) { return {console.at(address), console.at(address) + count}; }

    uint32_t call(uint32_t vector, uint32_t r4 = 0, uint32_t r5 = 0, uint32_t r6 = 0, uint32_t r7 = 0) { return console.unit->call<Env, uint32_t>(word(vector), r4, r5, r6, r7); }
    uint32_t gd(uint32_t function, uint32_t r4 = 0, uint32_t r5 = 0) { return call(kDiscVector, r4, r5, 0, function); }
    uint32_t font(uint32_t function) {
        console.ctx().r[1] = function;
        return call(kFontVector);
    }
};

}  // namespace

TEST_CASE(a_program_that_only_knows_the_rom) {
    Whole c;
    c.words(kParameters, {45150, 20, kFile, 0});
    c->start(kReader);
    uint64_t end = 0;
    unsigned runs = 0;
    while (c->run_until(end += 100000)) ++runs;                    // in pieces, as a port runs it frame by frame
    CHECK_EQ(c.word(kResult), 2u);
    CHECK(c.memory(kFile, 20 * 2048) == sectors_of(c.disc, 45150, 20));
    CHECK_EQ(c.word(kWords + 8), 20u * 2048);
    // The seek and twenty sectors, and the turn of the loop in which it noticed: twice 500 cycles for the ROM and 20 of its own.
    const uint64_t reading = kSeekTime + 20 * kSectorTime;
    CHECK(c->now() >= reading && c->now() < reading + 2 * 1020 + 1100);
    CHECK_EQ(runs, unsigned(c->now() / 100000));
    CHECK(c.word(kTurnsTaken) >= reading / 1020 && c.word(kTurnsTaken) <= reading / 1020 + 3);
}

TEST_CASE(where_the_vectors_point) {
    Whole c;
    // Programs with a list of the functions that they patch look for these.
    CHECK_EQ(c.word(kInformationVector), 0x8C003C00u);
    CHECK_EQ(c.word(kFontVector), 0x8C003D80u);
    CHECK_EQ(c.word(kFlashVector), 0x8C003D00u);
    CHECK_EQ(c.word(kDiscVector), 0x8C001000u);
    CHECK_EQ(c.word(kInsideVector), 0x8C0010F0u);
    CHECK_EQ(c.word(kSystemVector), 0x8C000800u);
    CHECK_EQ(work_area_sum(c.console.at(kRam)), 0);

    // A program can change one, and have all of them put back by the function that it still has the address of.
    c.words(kDiscVector, {0x12345678});
    const uint32_t answer = c->call<Env, uint32_t>(0x8C001000, 0u, 0u, 0xFFFFFFFFu, 0u);
    CHECK_EQ(answer, 0u);
    CHECK_EQ(c.word(kDiscVector), 0x8C001000u);
    // The second entrance does the same as the first one.
    const uint32_t id = c.call(kInsideVector, kNop, 0, 0, 0);
    CHECK_EQ(id, 1u);
    c.call(kInsideVector, 0, 0, 0, 2);
    CHECK_EQ(c.call(kDiscVector, id, kWords, 0, 1), 2u);
}

TEST_CASE(what_the_console_is) {
    Whole c;
    LogOfHolly log;
    CHECK_EQ(c.call(kInformationVector, 0, 0, 0, 3), 0x8C000068u);
    CHECK(c.memory(0x8C000068, 8) == std::vector<uint8_t>({0x4E, 0x55, 0x45, 0, 0, 0, 0, 1}));
    CHECK(c.memory(0x8C000070, 8) == std::vector<uint8_t>({'0', '0', '1', '1', '0', 0, 0, 0}));
    CHECK_EQ(c.word(0x8C000078), 0u);                              // the date
    CHECK_EQ(c.word(0x8C00007C), 0x00000100u);                     // English, stereo, starts by itself

    system::FlashSettings settings;
    settings.region = system::FlashRegion::europe;
    settings.broadcast = system::FlashBroadcast::pal;
    settings.language = system::FlashLanguage::french;
    settings.console_id = {9, 8, 7, 6, 5, 4, 3, 2};
    settings.date = 0x12345678;
    c.flash.set_settings(settings);
    CHECK_EQ(c.console.at(0x8C000068)[0], 0x4E);                   // when the program asks for it
    CHECK_EQ(c.call(kInformationVector, 0, 0, 0, 0), 0u);
    CHECK(c.memory(0x8C000068, 8) == std::vector<uint8_t>({9, 8, 7, 6, 5, 4, 3, 2}));
    CHECK(c.memory(0x8C000070, 5) == std::vector<uint8_t>({'0', '0', '2', '1', '1'}));
    CHECK_EQ(c.word(0x8C000078), 0x12345678u);
    CHECK_EQ(c.console.at(0x8C00007D)[0], 3);

    c.words(kFile + 704, {0x55555555});
    CHECK_EQ(c.call(kInformationVector, 9, kFile, 0, 2), 704u);
    CHECK(c.memory(kFile, 704) == std::vector<uint8_t>(704, 0));
    CHECK_EQ(c.word(kFile + 704), 0x55555555u);
    CHECK_EQ(c.call(kInformationVector, 10, kFile, 0, 2), 0xFFFFFFFFu);

    for (int i = 0; i < 2; ++i) CHECK_EQ(c.call(kInformationVector, 0, 0, 0, 1), 0xFFFFFFFFu);
    CHECK_EQ(log.with("system information function 1 is not known"), 1u);
    CHECK_EQ(c.call(kSystemVector, 77), 0xFFFFFFFFu);
    CHECK_EQ(log.with("system function 4D is not known"), 1u);
    CHECK_EQ(c.rom.unknown_calls(), 3u);
}

TEST_CASE(letters) {
    Whole c;
    LogOfHolly log;
    CHECK_EQ(c.font(0), 0xA0100020u);
    CHECK_EQ(c.console.read(0xA0100020, 4), uint64_t(0));          // blank
    std::vector<uint8_t> font(BootRom::kFontBytes);
    for (size_t i = 0; i < font.size(); ++i) font[i] = uint8_t(i * 7 + (i >> 8) + 1);
    c.rom.set_font(font);
    // The narrow A, the first of the wide ones, and the last picture.
    for (const uint32_t at : {0u, 33u * 36, 288u * 36, 288u * 36 + 7078u * 72 + 128u * 128 + 124}) {
        const uint32_t expected = uint32_t(font[at]) | uint32_t(font[at + 1]) << 8 | uint32_t(font[at + 2]) << 16 | uint32_t(font[at + 3]) << 24;
        CHECK_EQ(c.console.read(0xA0100020 + at, 4), uint64_t(expected));
    }
    CHECK_EQ(c.console.read(0xA0100020 + BootRom::kFontBytes, 4), uint64_t(0));
    c.rom.set_font(std::span<const uint8_t>(font).first(2));
    CHECK_EQ(c.console.read(0xA0100020, 4), uint64_t(font[0] | font[1] << 8));

    CHECK_EQ(c.font(1), 0u);
    CHECK_EQ(c.font(1), 0xFFFFFFFFu);                              // somebody has it
    CHECK_EQ(c.font(2), 0u);
    CHECK_EQ(c.font(1), 0u);
    CHECK_EQ(c.font(3), 0xFFFFFFFFu);
    CHECK_EQ(log.with("font function 3 is not known"), 1u);
}

TEST_CASE(words_of_the_rom) {
    Whole c;
    LogOfHolly log;
    CHECK_EQ(c.console.read(0x80000008, 4), uint64_t(0x44094409));
    CHECK_EQ(c.console.read(0xA000001C, 4), uint64_t(0x71294118));
    CHECK_EQ(c.console.read(0xA000044C, 4), uint64_t(0xE303D463));
    CHECK_EQ(c.console.read(0xA000044E, 2), uint64_t(0xE303));
    CHECK_EQ(c.console.read(0xA0000450, 4), uint64_t(0));
    c.console.write(0xA0000008, 0, 4);
    c.console.write(0xA000000C, 0, 4);
    CHECK_EQ(c.console.read(0xA0000008, 4), uint64_t(0x44094409));
    CHECK_EQ(log.with("cannot be written"), 1u);
}

TEST_CASE(settings_of_the_console) {
    Whole c;
    CHECK_EQ(c.call(kFlashVector, 3, kWords, 0, 0), 0u);           // the partition of the games
    CHECK_EQ(c.word(kWords), 0x10000u);
    CHECK_EQ(c.word(kWords + 4), 0x8000u);
    CHECK_EQ(c.call(kFlashVector, 5, kWords, 0, 0), 0xFFFFFFFFu);

    CHECK_EQ(c.call(kFlashVector, 0x1A000, kFile, 16, 1), 16u);
    CHECK(c.memory(kFile, 16) == std::vector<uint8_t>({'0', '0', '1', '1', '0', 'D', 'r', 'e', 'a', 'm', 'c', 'a', 's', 't', ' ', ' '}));
    CHECK_EQ(c.call(kFlashVector, 0x1FFFF, kFile, 2, 1), 0xFFFFFFFFu);
    CHECK_EQ(c.call(kFlashVector, 0, kFile, 0xFFFFFFFF, 1), 0xFFFFFFFFu);

    // Ones turn into zeros. To get them back, the partition has to be erased.
    c.words(kFile, {0x0F0F0F0F, 0});
    c.words(kFile + 16, {0xF0FFFFFF});
    CHECK_EQ(c.call(kFlashVector, 0x11000, kFile, 4, 2), 4u);
    CHECK_EQ(c.call(kFlashVector, 0x11000, kFile + 16, 4, 2), 4u);
    CHECK_EQ(c.call(kFlashVector, 0x11000, kWords, 8, 1), 8u);
    CHECK_EQ(c.word(kWords), 0x000F0F0Fu);
    CHECK_EQ(c.word(kWords + 4), 0xFFFFFFFFu);
    CHECK_EQ(c.call(kFlashVector, 0x1A000, kFile, 4, 2), 0xFFFFFFFFu);                          // the factory's is protected
    CHECK_EQ(c.call(kFlashVector, 0x11000, 0, 0, 3), 0xFFFFFFFFu);                              // no partition begins there
    CHECK_EQ(c.call(kFlashVector, 0x10000, 0, 0, 3), 0u);
    CHECK_EQ(c.call(kFlashVector, 0x11000, kWords, 4, 1), 4u);
    CHECK_EQ(c.word(kWords), 0xFFFFFFFFu);
    CHECK_EQ(c.call(kFlashVector, 0, 0, 0, 9), 0xFFFFFFFFu);
}

TEST_CASE(the_program_is_called_back) {
    Whole c(true);
    // Read by the processor, 2048 bytes at a time: the function asks for the next piece each time it is called.
    c.words(kParameters, {45150, 4});
    c.words(kPiece, {kFile, 2048});
    CHECK_EQ(c.gd(11, kCallback, 0xCAFE), 0u);
    const uint32_t id = c.gd(0, kStreamPio, kParameters);
    c.words(kRequest, {id});
    c.gd(2);
    CHECK_EQ(c.gd(1, id, kWords), 3u);
    CHECK_EQ(c.gd(12, id, kPiece), 0u);
    c.console.ctx().r[8] = 0x1234;
    for (uint32_t i = 1; i <= 3; ++i) {
        c.gd(2);
        CHECK_EQ(c.word(kCalled), i);
        CHECK_EQ(c.word(kArgument), 0xCAFEu);
        CHECK_EQ(c.gd(13, id, kWords), 0u);                        // the next one was asked for already, and this drive takes no time
        CHECK_EQ(c.word(kWords), (3 - i) * 2048);
    }
    c.gd(2);
    CHECK_EQ(c.word(kCalled), 3u);
    CHECK_EQ(c.console.ctx().r[8], 0x1234u);
    CHECK_EQ(c.gd(1, id, kWords), 3u);
    CHECK_EQ(c.gd(1, id, kWords), 2u);
    CHECK(c.memory(kFile, 4 * 2048) == sectors_of(c.disc, 45150, 4));

    // By transfers: function 5, as the program's handler of the interrupt calls it.
    const uint32_t next = c.gd(0, kStreamDma, kParameters);
    c.words(kRequest, {next});
    c.words(kPiece, {kFile + 0x10000, 8192});
    c.gd(2);
    CHECK_EQ(c.gd(6, next, kPiece), 0u);
    CHECK_EQ(c.gd(7, next, kWords), 0u);
    CHECK_EQ(c.word(kWords), 0u);
    CHECK_EQ(c.gd(5, kCallback, 77), 0u);
    CHECK_EQ(c.word(kCalled), 4u);
    CHECK_EQ(c.word(kArgument), 77u);
    c.gd(5, kCallback, 78);
    CHECK_EQ(c.word(kCalled), 4u);
    CHECK_EQ(c.gd(1, next, 0), 2u);                                // it need not want the words
    CHECK(c.memory(kFile + 0x10000, 4 * 2048) == sectors_of(c.disc, 45150, 4));
}

TEST_CASE(the_rest_of_the_disc_group) {
    Whole c;
    LogOfHolly log;
    CHECK_EQ(c.gd(4, kWords), 0u);
    CHECK_EQ(c.word(kWords), 1u);                                  // paused
    CHECK_EQ(c.word(kWords + 4), 0x80u);
    c.words(kWords, {1, 0, 0, 0});
    CHECK_EQ(c.gd(10, kWords), 0u);
    CHECK_EQ(c.word(kWords + 4), 0x2000u);
    CHECK_EQ(c.word(kWords + 12), 2048u);
    c.words(kWords, {0, 0x1000, 0, 2352});
    CHECK_EQ(c.gd(10, kWords), 0u);
    c.words(kWords, {1, 0, 0, 0});
    c.gd(10, kWords);
    CHECK_EQ(c.word(kWords + 12), 2352u);

    const uint32_t id = c.gd(0, kNop);
    CHECK_EQ(c.gd(0, kNop), 0u);
    CHECK_EQ(c.gd(8, id + 1), 0xFFFFFFFFu);
    CHECK_EQ(c.gd(8, id), 0u);
    c.gd(0, kNop);
    CHECK_EQ(c.gd(9), 0u);
    CHECK_EQ(c.gd(1, id + 1, kWords), 0u);                         // forgotten
    CHECK_EQ(c.gd(3), 0u);
    c.words(kWords, {1});
    c.gd(10, kWords);
    CHECK_EQ(c.word(kWords + 12), 2048u);                          // and the size of the sectors with it

    CHECK_EQ(c.gd(14), 0xFFFFFFFFu);
    CHECK_EQ(log.with("disc function E is not known"), 1u);
    CHECK_EQ(c.call(kDiscVector, 0, 0, 0xFFFFFFFF, 2), 0xFFFFFFFFu);
    CHECK_EQ(log.with("misc function 2 is not known"), 1u);
}

TEST_CASE(groups_of_the_programs_own) {
    Whole c;
    LogOfHolly log;
    CHECK_EQ(c.call(kDiscVector, 4, 5, 3, 6), 0xFFFFFFFFu);        // nobody is there
    CHECK_EQ(log.with("group and"), 1u);
    CHECK_EQ(c.call(kDiscVector, 3, kOwnGroup, 0xFFFFFFFF, 1), 0u);
    CHECK_EQ(c.call(kDiscVector, 4, 5, 3, 6), 456u);
    CHECK_EQ(c.call(kDiscVector, 3, kOther, 0xFFFFFFFF, 1), 0xFFFFFFFFu);                      // it is taken
    CHECK_EQ(c.call(kDiscVector, 4, 5, 3, 6), 456u);
    CHECK_EQ(c.call(kDiscVector, 3, 0, 0xFFFFFFFF, 1), 0u);
    CHECK_EQ(c.call(kDiscVector, 4, 5, 3, 6), 0xFFFFFFFFu);
    for (uint32_t wrong : {0u, 8u}) CHECK_EQ(c.call(kDiscVector, wrong, kOwnGroup, 0xFFFFFFFF, 1), 0xFFFFFFFFu);
}

TEST_CASE(leaving) {
    const struct { uint32_t number; BootRomExit where; } ways[] = {{0xFFFFFFFF, BootRomExit::reset}, {1, BootRomExit::menu}, {3, BootRomExit::cd_menu}};
    for (const auto& way : ways) {
        Whole c;
        LogOfHolly log;
        std::vector<BootRomExit> asked;
        if (way.number != 1) c.rom.on_exit([&](BootRomExit where) { asked.push_back(where); });                          // without an action it stops as well
        c.words(kParameters, {way.number});
        c.words(kResult, {99});
        c->start(kLeaver);
        CHECK(!c->run_until(100000));
        CHECK(c->stopped());
        CHECK_EQ(c.word(kResult), 99u);                            // the program did not go on
        CHECK_EQ(log.with("the program leaves"), 1u);
        if (way.number != 1) CHECK(asked == std::vector<BootRomExit>{way.where});
        CHECK(!c->run_until(200000));
    }
    // Another program begins in its place.
    Whole c;
    c.rom.on_exit([&](BootRomExit) { c->start(kOther); });
    c.words(kParameters, {1});
    c.words(kResult, {99});
    c.words(kTurnsTaken, {0});
    c->start(kLeaver);
    CHECK(!c->run_until(100000));
    CHECK_EQ(c.word(kTurnsTaken), 1u);
    CHECK_EQ(c.word(kResult), 99u);
}

TEST_CASE(the_disc_again) {
    Whole c;
    CHECK_EQ(c.call(kSystemVector, 2), 0u);
    CHECK(c.memory(0x8C008100, 7 * 2048) == sectors_of(c.disc, 45150, 7));
    c.drive.open_lid();
    CHECK_EQ(c.call(kSystemVector, 2), 0xFFFFFFFFu);
}

TEST_CASE(the_grey_picture) {
    Whole c;
    Registers holly, video;
    c->devices().add(0x005F6900, 0x100, holly, "Holly");
    c->devices().add(0x005F8000, 0x100, video, "PowerVR2");
    CHECK_EQ(c.call(kSystemVector, 0), 0x00C0BEBCu);
    CHECK((holly.accesses == std::vector<Registers::Access>{{0x005F6910, 0, 4, true}}));
    CHECK((video.accesses == std::vector<Registers::Access>{{0x005F8040, 0x00C0BEBC, 4, true}}));
    c->devices().remove(holly);
    c->devices().remove(video);
}

TEST_CASE(a_file_in_the_cache) {
    Whole c(true);
    c->cache_control(0x21);                                        // on, and half of it is memory
    c.words(kParameters, {45151, 1, 0x7C001000 - 1024, 0});        // across the end of the first bank, which begins again there
    const uint32_t id = c.gd(0, kReadDma, kParameters);
    c.gd(2);
    CHECK_EQ(c.gd(1, id, kWords), 2u);
    for (uint32_t i = 0; i < 1024; i += 100) {
        CHECK_EQ(c.console.read(0x7C001000 - 1024 + i, 1), uint64_t(data_byte(45151, i)));
        CHECK_EQ(c.console.read(0x7C000000 + i, 1), uint64_t(data_byte(45151, 1024 + i)));
    }
}

TEST_CASE(a_second_program) {
    // The machine starts another program: the ROM is as new for it.
    Whole c;
    c.gd(0, kNop);
    CHECK_EQ(c.font(1), 0u);
    c.call(kDiscVector, 3, kOwnGroup, 0xFFFFFFFF, 1);
    c.words(kFlashVector, {0});
    c.rom.install(*c.console.unit);
    CHECK_EQ(c.word(kFlashVector), 0x8C003D00u);
    CHECK_EQ(c.font(1), 0u);
    CHECK(c.gd(0, kNop) != 0);
    CHECK_EQ(c.call(kDiscVector, 4, 5, 3, 6), 0xFFFFFFFFu);
}

int main() {
    std::string why;
    if (!Machine::create(&why)) {
        std::printf("skipped: %s\n", why.c_str());
        return 77;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set_terminate(nue_test::on_terminate);
    RUN(a_program_that_only_knows_the_rom);
    RUN(where_the_vectors_point);
    RUN(what_the_console_is);
    RUN(letters);
    RUN(words_of_the_rom);
    RUN(settings_of_the_console);
    RUN(the_program_is_called_back);
    RUN(the_rest_of_the_disc_group);
    RUN(groups_of_the_programs_own);
    RUN(leaving);
    RUN(the_disc_again);
    RUN(the_grey_picture);
    RUN(a_file_in_the_cache);
    RUN(a_second_program);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
