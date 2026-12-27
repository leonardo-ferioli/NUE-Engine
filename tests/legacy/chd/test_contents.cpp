// What the records of an image say of its tracks: every type, the three kinds of text records, the table of the oldest images, sessions, DVDs, and records that make no sense.
#include "chd_writer.hpp"

#include "tracks.hpp"

namespace chd = nue::legacy::chd;

namespace {

chd::Record record(const char (&tag)[5], const std::string& text) {
    chd::Record r;
    r.tag = chd::record_tag(tag);
    r.bytes.assign(text.begin(), text.end());
    r.bytes.push_back(0);
    return r;
}

constexpr uint64_t kPlenty = uint64_t(2448) * 1'000'000;

bool read(const std::vector<chd::Record>& records, chd::Contents* out, std::string* error, uint32_t unit = 2448, uint64_t length = kPlenty) {
    error->clear();
    return chd::read_contents(records, unit, length, out, error);
}

// The message of a set of records that must be refused; "" when they are not.
std::string refused(const std::vector<chd::Record>& records, uint32_t unit = 2448, uint64_t length = kPlenty) {
    chd::Contents c;
    std::string error;
    return read(records, &c, &error, unit, length) ? "" : error;
}

}  // namespace

TEST_CASE(every_type_of_track) {
    struct { const char* name; int mode; uint32_t bytes; } const types[] = {
        {"MODE1", 1, 2048}, {"MODE1/2048", 1, 2048}, {"MODE1_RAW", 1, 2352}, {"MODE1/2352", 1, 2352}, {"MODE2", 2, 2336}, {"MODE2/2336", 2, 2336}, {"MODE2_FORM1", 2, 2048}, {"MODE2/2048", 2, 2048},
        {"MODE2_FORM2", 2, 2324}, {"MODE2/2324", 2, 2324}, {"MODE2_FORM_MIX", 2, 2336}, {"MODE2_RAW", 2, 2352}, {"MODE2/2352", 2, 2352}, {"CDI/2352", 2, 2352}, {"AUDIO", 0, 2352}, {"CDG", 0, 2352}};
    for (const auto& type : types) {
        chd::Contents c;
        std::string error;
        CHECK(read({record("CHTR", std::string("TRACK:1 TYPE:") + type.name + " SUBTYPE:NONE FRAMES:10")}, &c, &error));
        CHECK_EQ(c.tracks.size(), size_t(1));
        if (c.tracks.size() != 1) continue;
        CHECK_EQ(int(c.tracks[0].mode), type.mode);
        CHECK_EQ(c.tracks[0].audio, type.mode == 0);
        CHECK_EQ(c.tracks[0].sector_bytes, type.bytes);
        CHECK_EQ(c.tracks[0].frames, 10u);
        CHECK(!c.tracks[0].gd_rom);
    }
    CHECK(chd_test::contains(refused({record("CHTR", "TRACK:1 TYPE:MODE3 SUBTYPE:NONE FRAMES:10")}), "MODE3"));
}

TEST_CASE(tracks_with_pauses) {
    chd::Contents c;
    std::string error;
    // The order of the records does not matter. Each track begins at a multiple of 4.
    CHECK(read({record("CHT2", "TRACK:2 TYPE:AUDIO SUBTYPE:RW_RAW FRAMES:151 PREGAP:150 PGTYPE:VAUDIO PGSUB:RW_RAW POSTGAP:0"),
                record("CHT2", "TRACK:1 TYPE:MODE2_RAW SUBTYPE:NONE FRAMES:1001 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0"),
                record("CHT2", "TRACK:3 TYPE:AUDIO SUBTYPE:RW FRAMES:8 PREGAP:75 PGTYPE:MODE1 PGSUB:NONE POSTGAP:12")}, &c, &error, 2448, 2448 * (1004 + 152 + 8)));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(c.tracks.size(), size_t(3));
    if (c.tracks.size() != 3) return;
    CHECK_EQ(c.frames, 1164u);
    CHECK_EQ(int(c.tracks[0].number), 1);
    CHECK_EQ(c.tracks[0].image_frame, 0u);
    CHECK_EQ(c.tracks[1].image_frame, 1004u);
    CHECK_EQ(c.tracks[2].image_frame, 1156u);
    CHECK_EQ(c.tracks[1].pregap, 150u);
    CHECK(c.tracks[1].pregap_in_image);
    CHECK_EQ(c.tracks[2].pregap, 75u);
    CHECK(!c.tracks[2].pregap_in_image);
    CHECK_EQ(c.tracks[2].postgap, 12u);
    CHECK(c.tracks[0].subcode == chd::Subcode::none);
    CHECK(c.tracks[1].subcode == chd::Subcode::raw);
    CHECK(c.tracks[2].subcode == chd::Subcode::packed);
    CHECK(!c.audio_little_endian);
}

TEST_CASE(a_gd_rom) {
    const std::vector<std::string> lines = {"TRACK:1 TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:600 PAD:0 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0",
                                            "TRACK:2 TYPE:AUDIO SUBTYPE:NONE FRAMES:44250 PAD:43575 PREGAP:150 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0",
                                            "TRACK:3 TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:504150 PAD:0 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0"};
    chd::Contents c;
    std::string error;
    CHECK(read({record("CHGD", lines[0]), record("CHGD", lines[1]), record("CHGD", lines[2])}, &c, &error));
    CHECK_EQ(c.tracks.size(), size_t(3));
    if (c.tracks.size() != 3) return;
    CHECK(c.tracks[0].gd_rom && c.tracks[1].gd_rom && c.tracks[2].gd_rom);
    CHECK_EQ(c.tracks[1].pad, 43575u);
    CHECK_EQ(c.tracks[1].pregap, 150u);
    // 600 + 150 + 44250 is where the second area begins on every disc.
    CHECK_EQ(c.tracks[0].frames + c.tracks[1].pregap + c.tracks[1].frames, 45000u);
    CHECK_EQ(c.tracks[2].image_frame, 600u + 44252u);
    CHECK(!c.audio_little_endian);
    CHECK(read({record("CHGT", lines[0]), record("CHGT", lines[1]), record("CHGT", lines[2])}, &c, &error));
    CHECK(c.audio_little_endian);
    CHECK(c.tracks[2].gd_rom);
    CHECK(chd_test::contains(refused({record("CHGD", lines[0]), record("CHTR", "TRACK:2 TYPE:AUDIO SUBTYPE:NONE FRAMES:4")}), "GD-ROM"));
}

TEST_CASE(sessions) {
    const auto track = [](int n) { return record("CHT2", "TRACK:" + std::to_string(n) + " TYPE:AUDIO SUBTYPE:NONE FRAMES:4 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0"); };
    chd::Contents c;
    std::string error;
    CHECK(read({record("CHSE", "SESSION:1 TRACK:1"), track(1), track(2), record("CHSE", "SESSION:2 TRACK:3"), track(3)}, &c, &error));
    CHECK(c.tracks.size() == 3 && c.tracks[0].session == 1 && c.tracks[1].session == 1 && c.tracks[2].session == 2);
    CHECK(read({track(1), track(2), track(3), record("CHSE", "SESSION:1 TRACK:1"), record("CHSE", "SESSION:2 TRACK:2")}, &c, &error));
    CHECK(c.tracks.size() == 3 && c.tracks[0].session == 1 && c.tracks[1].session == 2 && c.tracks[2].session == 2);
    // The first ones that were written do not name a track: it is the one whose record follows.
    CHECK(read({record("CHSE", "SESSION:1"), track(1), record("CHSE", "SESSION:2"), track(2), track(3)}, &c, &error));
    CHECK(c.tracks.size() == 3 && c.tracks[0].session == 1 && c.tracks[1].session == 2 && c.tracks[2].session == 2);
    CHECK(read({track(1)}, &c, &error) && c.tracks[0].session == 1);
    CHECK(chd_test::contains(refused({record("CHSE", "SESSION:2 TRACK:1"), track(1)}), "session"));
}

TEST_CASE(the_oldest_table) {
    // Two tracks: MODE1_RAW with subcode that is there but packed, AUDIO without any; frames, and the frames that fill them up, which are not always those of the rule.
    const uint32_t words[1 + 2 * 6] = {2, 1, 0, 2352, 96, 1001, 3, 7, 2, 2352, 0, 500, 8};
    for (const bool big : {false, true}) {
        chd::Record r;
        r.tag = chd::record_tag("CHCD");
        for (size_t i = 0; i < 1 + 99 * 6; ++i) {
            const uint32_t v = i < std::size(words) ? words[i] : 0;
            for (int b = 0; b < 4; ++b) r.bytes.push_back(uint8_t(v >> (big ? 24 - b * 8 : b * 8)));
        }
        chd::Contents c;
        std::string error;
        CHECK(read({r}, &c, &error));
        CHECK_EQ(c.tracks.size(), size_t(2));
        if (c.tracks.size() != 2) continue;
        CHECK_EQ(int(c.tracks[0].mode), 1);
        CHECK(c.tracks[0].subcode == chd::Subcode::packed);
        CHECK_EQ(c.tracks[0].frames, 1001u);
        CHECK(c.tracks[1].audio);
        CHECK(c.tracks[1].subcode == chd::Subcode::none);
        CHECK_EQ(c.tracks[1].image_frame, 1004u);
        CHECK_EQ(c.tracks[1].frames, 500u);
        r.bytes.resize(4 + 2 * 24 - 1);
        CHECK(chd_test::contains(refused({r}), "table"));
    }
}

TEST_CASE(a_dvd) {
    chd::Contents c;
    std::string error;
    chd::Record dvd;
    dvd.tag = chd::record_tag("DVD ");
    CHECK(read({dvd}, &c, &error, 2048, 2048 * 2'000'000ull));
    CHECK(c.dvd && c.tracks.size() == 1 && c.tracks[0].frames == 2'000'000 && c.tracks[0].sector_bytes == 2048 && c.frames == 2'000'000);
    CHECK(read({}, &c, &error, 2048, 2048 * 16));                  // made without being told
    CHECK(c.dvd);
    CHECK(chd_test::contains(refused({dvd}, 2048, 2048 * 16 + 1), "2048"));
    CHECK(chd_test::contains(refused({dvd}, 512, 2048 * 16), "2048"));
}

TEST_CASE(records_that_make_no_sense) {
    const auto lone = [](const std::string& text) { return refused({record("CHT2", text)}); };
    CHECK(lone("TRACK:1 TYPE:AUDIO SUBTYPE:NONE FRAMES:4").empty());
    CHECK(chd_test::contains(lone(""), "record"));
    CHECK(chd_test::contains(lone("TYPE:AUDIO SUBTYPE:NONE FRAMES:4"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO SUBTYPE:NONE"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 SUBTYPE:NONE FRAMES:4"), "record"));
    CHECK(chd_test::contains(lone("TRACK:0 TYPE:AUDIO FRAMES:4"), "record"));
    CHECK(chd_test::contains(lone("TRACK:100 TYPE:AUDIO FRAMES:4"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO FRAMES:-4"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO FRAMES:4x"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO FRAMES:"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO FRAMES:99999999999"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO FRAMES:4 PREGAP:-1"), "record"));
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO FRAMES:4 PREGAP:5 PGTYPE:VAUDIO"), "record"));                  // more of a pregap than there is of the track
    CHECK(chd_test::contains(lone("TRACK:1 TYPE:AUDIO FRAMES:4 PREGAP:2 PGTYPE:VTAPE"), "record"));
    CHECK(chd_test::contains(refused({record("CHGD", "TRACK:1 TYPE:AUDIO FRAMES:4 PAD:5")}), "record"));
    CHECK(chd_test::contains(lone("TRACK:2 TYPE:AUDIO FRAMES:4"), "track 1"));
    CHECK(chd_test::contains(refused({record("CHTR", "TRACK:1 TYPE:AUDIO FRAMES:4"), record("CHTR", "TRACK:1 TYPE:AUDIO FRAMES:4")}), "track 2"));
    CHECK(chd_test::contains(refused({record("CHTR", "TRACK:1 TYPE:AUDIO FRAMES:4")}, 2352), "2448"));
    CHECK(chd_test::contains(refused({record("CHTR", "TRACK:1 TYPE:AUDIO FRAMES:5")}, 2448, 2448 * 4), "shorter"));
    CHECK(chd_test::contains(refused({record("GDDD", "CYLS:100,HEADS:4,SECS:16,BPS:512")}, 512), "hard disk"));
    CHECK(chd_test::contains(refused({record("GDDD", "CYLS:100,HEADS:4,SECS:16,BPS:2048")}, 2048), "hard disk"));
    CHECK(chd_test::contains(refused({record("AVAV", "FPS:29.970000 WIDTH:720 HEIGHT:524 INTERLACED:1 CHANNELS:2 SAMPLERATE:48000")}, 1000), "laser"));
    CHECK(chd_test::contains(refused({}, 4096), "tracks"));
}

TEST_MAIN_BEGIN
    RUN(every_type_of_track);
    RUN(tracks_with_pauses);
    RUN(a_gd_rom);
    RUN(sessions);
    RUN(the_oldest_table);
    RUN(a_dvd);
    RUN(records_that_make_no_sense);
TEST_MAIN_END
