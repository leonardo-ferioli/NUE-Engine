// What is where on a disc, and which bytes of a sector a command gives. The words of a table of contents are those of KallistiOS (dc/cdrom.h: TOC_LBA, TOC_ADR, TOC_CTRL, TOC_TRACK), worked out by hand; the places in a
// sector are ECMA-130 (12 bytes of synchronisation, 4 of header) and the CD-ROM XA description (8 of subheader, twice the same four).
#include "gdrom_disc.hpp"
#include "nue_test.h"

#include "gdrom/layout.hpp"
#include "gdrom/packets.hpp"
#include "gdrom/security.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using namespace nue::legacy::dreamcast::system::gdrom;

TEST_CASE(tables_of_contents) {
    const TestDisc disc = gd_rom();
    uint32_t words[kTocWords];
    CHECK(toc(disc, 0, words));
    CHECK_EQ(words[0], 0x41000096u);
    CHECK_EQ(words[1], 0x010002EEu);
    for (uint32_t i = 2; i < 99; ++i) CHECK_EQ(words[i], 0xFFFFFFFFu);
    CHECK_EQ(words[99], 0x41010000u);
    CHECK_EQ(words[100], 0x01020000u);
    CHECK_EQ(words[101], 0x010003E8u);

    CHECK(toc(disc, 1, words));
    CHECK_EQ(words[0], 0xFFFFFFFFu);
    CHECK_EQ(words[1], 0xFFFFFFFFu);
    CHECK_EQ(words[2], 0x4100B05Eu);
    CHECK_EQ(words[3], 0x0100B252u);                               // 45650
    CHECK_EQ(words[5], 0x4100B3E2u);                               // 46050
    CHECK_EQ(words[99], 0x41030000u);
    CHECK_EQ(words[100], 0x41060000u);
    CHECK_EQ(words[101], 0x410861B4u);                             // 549300

    const TestDisc cd = written_cd();
    CHECK(toc(cd, 0, words));
    CHECK_EQ(words[0], 0x01000096u);
    CHECK_EQ(words[1], 0x41002E4Cu);
    CHECK_EQ(words[99], 0x01010000u);
    CHECK_EQ(words[101], 0x41003040u);
    CHECK(!toc(cd, 1, words));
    CHECK_EQ(words[0], 0xFFFFFFFFu);
    CHECK_EQ(words[101], 0xFFFFFFFFu);
    last_session(cd, words);
    CHECK_EQ(words[0], 0xFFFFFFFFu);
    CHECK_EQ(words[1], 0x41002E4Cu);
    CHECK_EQ(words[99], 0x41020000u);
    CHECK_EQ(words[100], 0x41020000u);
}

TEST_CASE(sessions) {
    const auto is = [](const Session& s, unsigned first, uint32_t fad) { return s.first == first && s.fad == fad; };
    const TestDisc gd = gd_rom(), cd = written_cd(), music = music_cd();
    CHECK(is(session(gd, 0), 2, 549300));
    CHECK(is(session(gd, 1), 1, 150));
    CHECK(is(session(gd, 2), 3, 45150));
    CHECK(is(session(gd, 3), 0, 0xFFFFFF));
    CHECK(is(session(cd, 0), 2, 12352));
    CHECK(is(session(cd, 2), 2, 11852));
    CHECK(is(session(music, 0), 1, 2000));
    CHECK(is(session(music, 1), 1, 150));
    CHECK(is(session(music, 2), 0, 0xFFFFFF));
}

TEST_CASE(which_track) {
    const TestDisc disc = gd_rom();
    const auto number = [&](uint32_t fad) { const GdTrack* t = track_at(disc, fad); return t ? unsigned(t->number) : 0u; };
    CHECK_EQ(number(149), 0u);
    CHECK_EQ(number(150), 1u);
    CHECK_EQ(number(700), 1u);                                     // the pause behind it
    CHECK_EQ(number(999), 2u);
    CHECK_EQ(number(1000), 0u);
    CHECK_EQ(number(45149), 0u);                                   // between the areas is nothing
    CHECK_EQ(number(45150), 3u);
    CHECK_EQ(number(45799), 4u);
    CHECK_EQ(number(45800), 5u);
    CHECK_EQ(number(549299), 6u);
    CHECK_EQ(number(549300), 0u);
    CHECK(track_numbered(disc, 5) == &disc.tracks()[4]);
    CHECK(track_numbered(disc, 7) == nullptr);
}

TEST_CASE(types) {
    TestDisc gd = gd_rom(), cd = written_cd(), music = music_cd();
    CHECK_EQ(type_of(gd), 0x80u);
    CHECK_EQ(type_of(cd), 0x20u);
    cd.mode = 1;
    CHECK_EQ(type_of(cd), 0x10u);
    CHECK_EQ(type_of(music), 0x00u);
}

TEST_CASE(times) {
    CHECK_EQ(to_fad(0, 2, 0), 150u);
    CHECK_EQ(to_fad(10, 2, 0), 45150u);
    const Msf end = to_msf(549300);                                // 122 minutes, 4 seconds
    CHECK_EQ(end.minute, 122u);
    CHECK_EQ(end.second, 4u);
    CHECK_EQ(end.frame, 0u);
    CHECK_EQ(bcd(59), 0x59u);
    CHECK_EQ(bcd(122), 0xC2u);
}

TEST_CASE(parts_of_a_sector) {
    enum : unsigned { kOther = 1, kData = 2, kSubheader = 4, kHeader = 8 };
    struct Case { uint8_t mode; bool second_form; unsigned expected, parts; int offset; unsigned bytes; };                    // offset -1: the wrong kind of sector, -2: no such choice
    const Case cases[] = {
        {1, false, 0, kData, 16, 2048}, {1, false, 2, kData, 16, 2048}, {1, false, 3, kData, -1, 0}, {1, false, 4, kData, -1, 0}, {1, false, 1, kData, -1, 0},
        {1, false, 0, kHeader | kData, 12, 2052}, {1, false, 0, kHeader | kSubheader | kData, 12, 2052}, {1, false, 0, kHeader, 12, 4}, {1, false, 0, 15, 0, 2352},
        {1, false, 0, kOther, -2, 0}, {1, false, 0, kOther | kData, -2, 0}, {1, false, 0, 0, -2, 0},
        {2, false, 0, kData, 24, 2048}, {2, false, 4, kData, 24, 2048}, {2, false, 3, kData, 24, 2048}, {2, false, 5, kData, -1, 0}, {2, false, 2, kData, -1, 0}, {2, false, 6, kData, 16, 2336},
        {2, false, 0, kSubheader | kData, 16, 2056}, {2, false, 0, 14, 12, 2060}, {2, false, 0, kHeader | kData, -2, 0}, {2, false, 0, kSubheader, 16, 8},
        {2, true, 0, kData, 24, 2324}, {2, true, 5, kData, 24, 2324}, {2, true, 4, kData, -1, 0}, {2, true, 0, kSubheader | kData, 16, 2332},
    };
    TestDisc disc = gd_rom();
    for (const Case& c : cases) {
        disc.mode = c.mode;
        disc.second_form = c.second_form;
        uint8_t sector[kWhole];
        CHECK(disc.read_raw(200, sector));
        Form form;
        Sense why;
        const bool right = form_of(sector, false, c.expected, c.parts, &form, &why);
        CHECK_EQ(right, c.offset >= 0);
        if (c.offset == -1) CHECK(why == sense::kOtherKind);
        if (c.offset == -2) CHECK(why == sense::kBadField);
        if (!right || c.offset < 0) continue;
        CHECK_EQ(form.bytes, c.bytes);
        if (form.cooked) CHECK_EQ(c.bytes, 2048u);                 // the disc knows where they are
        else CHECK_EQ(int(form.offset), c.offset);
    }
    uint8_t music[kWhole] = {};
    Form form;
    Sense why;
    CHECK(form_of(music, true, 0, kData, &form, &why) && form.bytes == 2352 && !form.cooked);
    CHECK(form_of(music, true, 1, kData, &form, &why));
    CHECK(!form_of(music, true, 2, kData, &form, &why) && why == sense::kOtherKind);
    CHECK(!form_of(music, true, 0, kHeader, &form, &why) && why == sense::kBadField);
}

TEST_CASE(the_check_of_the_disc) {
    TestDisc gd = gd_rom(), cd = written_cd();
    const std::vector<uint8_t> reply = security_reply(gd), values = spread_values(reply, 1000);
    CHECK_EQ(reply.size(), 1012u);
    CHECK_EQ(values.size(), 43u);
    if (values.size() == 43) {
        CHECK_EQ(values[0], 0x1Fu);
        CHECK(std::string(values.begin() + 1, values.begin() + 11) == "T-0000N   ");
        CHECK(std::string(values.begin() + 11, values.begin() + 27) == "NUE TEST MAKER  ");
        CHECK(std::string(values.begin() + 27, values.end()) == "NUE TEST CONSOLE");
    }
    const std::vector<uint8_t> other = spread_values(security_reply(cd), 43);
    CHECK_EQ(other.size(), 43u);
    CHECK(!other.empty() && other[0] == 0x10 && std::all_of(other.begin() + 1, other.end(), [](uint8_t v) { return v == 0; }));
    // Twice the distance between two values, as a drive may answer: read the same way.
    CHECK(spread_values({9, 4, 0, 0x41, 7, 3, 0x42, 1, 5, 2, 2, 0x43}, 3) == std::vector<uint8_t>({0x41, 0x42, 0x43}));
    CHECK_EQ(spread_values(command_list(), 100).size(), 14u);
}

TEST_MAIN_BEGIN
    RUN(tables_of_contents);
    RUN(sessions);
    RUN(which_track);
    RUN(types);
    RUN(times);
    RUN(parts_of_a_sector);
    RUN(the_check_of_the_disc);
TEST_MAIN_END
