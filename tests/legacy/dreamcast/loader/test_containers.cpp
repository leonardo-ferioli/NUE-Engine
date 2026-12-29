// The same disc out of every kind of file: its tracks, every sector of them as data and whole, and what lies between them. The files are written by loader_images.hpp after the descriptions of the formats.
#include "loader_images.hpp"

#include "nue_legacy/dreamcast/loader/boot_info.hpp"

using namespace loader_test;
using dreamcast::GdDisc;

static Bytes third_track() {
    Bytes t = boot_area();
    add(t, noise(40 * 2048, 3));
    return t;
}
static TestDisc small_gd_rom() { return gd_rom(third_track(), noise(20 * 2048, 6)); }

// `pauses_kept`: whether the image has them. Otherwise they are a part of the gap behind the track before.
static void check_same(GdDisc* disc, const std::string& error, const TestDisc& expected, bool pauses_kept, const char* what) {
    const int before = nue_test::failures();
    CHECK(disc != nullptr);
    if (!disc) { std::printf("  %s: %s\n", what, error.c_str()); return; }
    CHECK(disc->kind() == (expected.gd_rom ? GdDisc::Kind::gd_rom : GdDisc::Kind::cd_rom));
    CHECK_EQ(disc->tracks().size(), expected.tracks.size());
    CHECK_EQ(disc->boot_area(), expected.gd_rom ? 45150u : kCdData);
    CHECK_EQ(disc->lead_out(true), expected.gd_rom ? 549300u : expected.tracks.back().end());
    CHECK_EQ(disc->lead_out(false), expected.gd_rom ? expected.tracks[1].end() : expected.tracks.back().end());
    if (disc->tracks().size() != expected.tracks.size()) return;
    uint8_t data[2048], raw[2352];
    for (size_t i = 0; i < expected.tracks.size(); ++i) {
        const Track& t = expected.tracks[i];
        const dreamcast::GdTrack& d = disc->tracks()[i];
        const bool last_of_area = i + 1 == expected.tracks.size() || expected.tracks[i + 1].session != t.session;
        const uint32_t end = last_of_area ? t.end() : expected.tracks[i + 1].first, gap_end = last_of_area || !pauses_kept ? end : end - expected.tracks[i + 1].pause;
        CHECK_EQ(d.number, i + 1);
        CHECK_EQ(d.control, t.audio ? 0 : 4);
        CHECK_EQ(d.high_density, t.session == expected.tracks.back().session);
        CHECK_EQ(d.first, t.first);
        CHECK_EQ(d.end, end);
        uint32_t wrong = 0;
        for (uint32_t fad = t.first; fad < t.end(); ++fad) {
            if (disc->read_data(fad, data) == t.audio || !disc->read_raw(fad, raw)) { ++wrong; continue; }
            if (t.audio) { wrong += std::memcmp(raw, t.sector(fad), 2352) != 0; continue; }
            const Bytes whole = raw_sector(t.sector(fad), fad, t.mode);
            wrong += std::memcmp(data, t.sector(fad), 2048) != 0 || std::memcmp(raw, whole.data(), t.mode == 2 ? 2076 : 2072) != 0;
        }
        CHECK_EQ(wrong, 0u);
        if (pauses_kept) for (uint32_t fad = t.first - t.pause; fad < t.first; ++fad) wrong += !disc->read_raw(fad, raw) || std::memcmp(raw, t.sector(fad), 2352) != 0;
        CHECK_EQ(wrong, 0u);
        if (gap_end > t.end()) {                                   // silence, or empty sectors of data
            const uint32_t gap = gap_end - 1;
            CHECK(disc->read_raw(gap, raw));
            const size_t from = t.audio ? 0 : t.mode == 2 ? 24 : 16, size = t.audio ? 2352 : 2048;
            CHECK(std::all_of(raw + from, raw + from + size, [](uint8_t b) { return b == 0; }));
            CHECK_EQ(disc->read_data(gap, data), !t.audio);
            if (!t.audio) CHECK(std::all_of(data, data + 2048, [](uint8_t b) { return b == 0; }));
        }
        if (last_of_area) {
            CHECK(!disc->read_raw(end, raw));
            CHECK(!disc->read_data(end, data));
        }
    }
    CHECK(!disc->read_raw(UINT32_MAX, raw));
    dreamcast::BootInfo info;
    CHECK(dreamcast::read_boot_info(*disc, &info));
    CHECK_STR(info.title.c_str(), "A DISC OF THE TESTS");
    if (nue_test::failures() != before) std::printf("  that was %s\n", what);
}

TEST_CASE(in_memory) {
    std::string error;
    TestDisc d = small_gd_rom();
    check_same(d.open(&error).get(), error, d, true, "a GD-ROM in memory");
    d.tracks[1] = sound(600, 310, 2, 1, 150);
    check_same(d.open(&error).get(), error, d, true, "a GD-ROM with the pause of its sound");
    d = boot_cd(third_track());
    check_same(d.open(&error).get(), error, d, true, "a CD in memory");
    uint8_t raw[2352];
    const auto disc = d.open();
    CHECK(disc && !disc->read_raw(0, raw) && !disc->read_raw(149, raw) && disc->read_raw(150, raw) && !disc->read_raw(kCdData - 1, raw));
    // Without places: the console's areas and the usual distance between two sessions.
    for (const bool gd : {true, false}) {
        d = gd ? gd_rom(third_track()) : boot_cd(third_track());
        std::vector<dreamcast::TrackImage> images;
        for (const Track& t : d.tracks) {
            dreamcast::TrackImage i;
            i.data = dreamcast::track_data(t.bytes, t.sector_bytes());
            i.sectors = t.sectors();
            i.sector_bytes = t.sector_bytes();
            i.audio = t.audio;
            i.mode = t.mode;
            i.session = gd ? t.session : uint8_t(0);               // unknown on the CD: a last track with data is a session of its own
            i.gap = gd && images.size() == 1 ? 150 : 0;
            images.push_back(std::move(i));
        }
        check_same(dreamcast::disc_from_tracks(std::move(images), gd, &error).get(), error, d, true, gd ? "a GD-ROM without places" : "a CD without places or sessions");
    }
}

TEST_CASE(gdi) {
    const Folder folder("gdi");
    std::string error;
    TestDisc d = small_gd_rom();
    d.tracks[1] = sound(600, 310, 2, 1, 150);
    for (const uint32_t bytes : {2048u, 2352u, 2336u, 2448u}) {
        if (bytes == 2336) for (Track& t : d.tracks) t.mode = 2;   // only mode 2 can be kept in 2336 bytes
        check_same(dreamcast::open_disc(write_gdi(folder, d, bytes), &error).get(), error, d, false, ("a .gdi with sectors of " + std::to_string(bytes)).c_str());
        if (bytes == 2336) for (Track& t : d.tracks) t.mode = 1;
    }
    // Names without quotes, with spaces in them, in other capitals, from another folder; two tracks in one file; no place in the file at all.
    d = gd_rom(third_track());
    Bytes both = d.tracks[0].bytes;
    add(both, d.tracks[1].bytes);
    folder.write("first area.dat", both);
    folder.write("THIRD.BIN", d.tracks[2].bytes);
    const std::string offset = std::to_string(d.tracks[0].bytes.size());
    const std::string path = folder.write("other.gdi", "\n3\n\n1 0 4 2048 First Area.dat 0\n2 450 0 2352 First Area.dat " + offset + "\n 3   45000 4 2048 C:\\games\\third.bin");
    check_same(dreamcast::open_disc(path, &error).get(), error, d, true, "a .gdi written by hand");
}

TEST_CASE(cue) {
    const Folder folder("cue");
    std::string error;
    TestDisc d = small_gd_rom();
    d.tracks[1] = sound(600, 310, 2, 1, 150);
    d.tracks[4] = data(kLastTrack, noise(20 * 2048, 6), 2);
    for (const uint32_t bytes : {2048u, 2352u}) check_same(dreamcast::open_disc(write_cue(folder, d, bytes), &error).get(), error, d, true, "a .cue of a GD-ROM");
    d = boot_cd(third_track());
    for (const uint32_t bytes : {2048u, 2336u, 2352u}) check_same(dreamcast::open_disc(write_cue(folder, d, bytes), &error).get(), error, d, true, "a .cue of a CD with a file for each track");
    check_same(dreamcast::open_disc(write_cue_of_one_file(folder, d, true, "one"), &error).get(), error, d, true, "a .cue of a CD in one .bin");
    check_same(dreamcast::open_disc(write_cue_of_one_file(folder, d, false, "gone"), &error).get(), error, d, true, "a .cue of a CD in one .img");
    // Nothing about sessions: the addresses in the sectors tell where the data begin.
    folder.write("a.bin", stored_track(d.tracks[0], 2352));
    folder.write("b.bin", stored_track(d.tracks[1], 2352));
    folder.write("c.bin", stored_track(d.tracks[1], 2048));
    check_same(dreamcast::open_disc(folder.write("plain.cue", std::string("FILE a.bin BINARY\nTRACK 1 AUDIO\nINDEX 1 0:0:0\nFILE b.bin BINARY\nTRACK 2 MODE2/2352\nINDEX 1 0:0:0\n")), &error).get(), error, d, true, "a .cue without sessions");
    check_same(dreamcast::open_disc(folder.write("plainer.cue", std::string("FILE a.bin BINARY\nTRACK 1 AUDIO\nINDEX 1 0:0:0\nFILE c.bin BINARY\nTRACK 2 MODE2/2048\nINDEX 1 0:0:0\n")), &error).get(), error, d, true, "a .cue without sessions or addresses");
}

TEST_CASE(sound_in_other_files) {
    const Folder folder("sound");
    std::string error;
    const TestDisc d = boot_cd(third_track());
    folder.write("data.bin", stored_track(d.tracks[1], 2352));
    const std::string rest = "\nTRACK 1 AUDIO\nINDEX 1 00:00:00\nFILE data.bin BINARY\nTRACK 2 MODE2/2352\nINDEX 1 00:00:00\n";
    folder.write("swapped.bin", stored_track(d.tracks[0], 2352, true));
    check_same(dreamcast::open_disc(folder.write("swapped.cue", "FILE swapped.bin MOTOROLA" + rest), &error).get(), error, d, true, "samples with the high byte first");
    Bytes wave;
    const auto name = [&](const char* text) { wave.insert(wave.end(), text, text + 4); };
    const uint32_t size = uint32_t(d.tracks[0].bytes.size());
    name("RIFF"); little(wave, 4 + 24 + 12 + 8 + size, 4); name("WAVE");
    name("fmt "); little(wave, 16, 4); little(wave, 1, 2); little(wave, 2, 2); little(wave, 44100, 4); little(wave, 176400, 4); little(wave, 4, 2); little(wave, 16, 2);
    name("LIST"); little(wave, 3, 4); little(wave, 0x414141, 4);          // three bytes, and one that fills up
    name("data"); little(wave, size, 4);
    add(wave, d.tracks[0].bytes);
    folder.write("sound.wav", wave);
    check_same(dreamcast::open_disc(folder.write("wave.cue", "FILE sound.wav WAVE" + rest), &error).get(), error, d, true, "samples in a WAVE file");
    wave[22] = 1;                                                  // one channel
    folder.write("sound.wav", wave);
    CHECK(!dreamcast::open_disc(folder.name("wave.cue"), &error));
    CHECK(contains(error, "44100"));
    CHECK(!dreamcast::open_disc(folder.write("mp3.cue", "FILE sound.wav MP3" + rest), &error));
    CHECK(contains(error, "MP3"));
}

TEST_CASE(cdi) {
    const Folder folder("cdi");
    std::string error;
    const uint32_t kVersions[] = {0x80000004, 0x80000005, 0x80000006};
    TestDisc d = boot_cd(third_track());
    for (const uint32_t version : kVersions)
        for (const uint32_t bytes : {2048u, 2336u, 2352u, 2448u}) check_same(dreamcast::open_disc(folder.write("disc.cdi", cdi_image(d, version, 29, true, bytes)), &error).get(), error, d, true, ("a .cdi of version " + std::to_string(version - 0x80000002) + " with sectors of " + std::to_string(bytes)).c_str());
    for (const size_t tail : {size_t(29), size_t(38)}) for (const bool end : {true, false})
        check_same(dreamcast::open_disc(folder.write("disc.cdi", cdi_image(d, kVersions[0], tail, end)), &error).get(), error, d, true, ("a .cdi of version 2 with a tail of " + std::to_string(tail) + (end ? "" : " and no end")).c_str());
    // Two tracks in the first session, and data of mode 1.
    d.tracks.insert(d.tracks.begin() + 1, sound(150 + 302 + 150, 310, 9));
    d.tracks[2].first = d.tracks[1].end() + 11400;
    d.tracks[2].mode = 1;
    std::string wrong;
    const auto disc = dreamcast::open_disc(folder.write("three.cdi", cdi_image(d, kVersions[2], 29, true, 2352)), &wrong);
    CHECK(disc != nullptr);
    if (disc) {
        CHECK_EQ(disc->tracks().size(), 3u);
        CHECK_EQ(disc->tracks()[1].first, 602u);
        CHECK_EQ(disc->tracks()[0].end, 602u);
        CHECK_EQ(disc->boot_area(), 602u + 310 + 11400);
        CHECK(!disc->tracks()[1].high_density && disc->tracks()[2].high_density);
        uint8_t bytes[2048];
        CHECK(disc->read_data(disc->boot_area() + 20, bytes) && !std::memcmp(bytes, d.tracks[2].bytes.data() + 20 * 2048, 2048));
    }
}

TEST_MAIN_BEGIN
    RUN(in_memory);
    RUN(gdi);
    RUN(cue);
    RUN(sound_in_other_files);
    RUN(cdi);
TEST_MAIN_END
