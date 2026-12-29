// Damaged and cut images: a message or a disc whose sectors can be asked for, never a crash (the job with the sanitizers runs this too); and tracks that cannot be a disc.
#include "loader_images.hpp"

using namespace loader_test;
using dreamcast::TrackImage;

static uint32_t opened = 0, refused = 0;
// Opens it, and reads around the edges of everything that it says it has.
static void survive(const std::string& path) {
    std::string error;
    const auto disc = dreamcast::open_disc(path, &error);
    if (!disc) { ++refused; CHECK(!error.empty()); return; }
    ++opened;
    uint8_t raw[2352];
    CHECK(!disc->tracks().empty());
    for (const dreamcast::GdTrack& t : disc->tracks()) {
        CHECK(t.first < t.end);
        for (const uint32_t fad : {t.first - 1, t.first, t.first + 1, t.end - 1, t.end}) { disc->read_data(fad, raw); disc->read_raw(fad, raw); }
    }
    disc->read_data(disc->boot_area(), raw);
    dreamcast::boot_view(*disc)->read_q(disc->lead_out(true), raw);
}

TEST_CASE(cdi_descriptions) {
    const Folder folder("damaged_cdi");
    TestDisc d = boot_cd(boot_area());
    d.tracks[0] = sound(150, 2, 1);
    for (const uint32_t version : {0x80000004u, 0x80000005u, 0x80000006u}) {
        const Bytes whole = cdi_image(d, version, 29, true, 2336, 2);
        const size_t begin = size_t((2 + 2) * 2352) + size_t((2 + 16) * 2336);     // of the description
        // Every length that cuts the description, which then has no end: refused.
        const uint32_t before = opened;
        for (size_t size = begin; size < whole.size(); size += 7) survive(folder.write("cut.cdi", Bytes(whole.begin(), whole.begin() + std::ptrdiff_t(size))));
        CHECK_EQ(opened, before);
        // Every byte of it changed.
        uint32_t seed = version;
        for (size_t at = begin; at < whole.size(); ++at) {
            Bytes b = whole;
            seed = seed * 1664525 + 1013904223;
            b[at] = uint8_t(b[at] ^ (1u << (seed >> 29)));
            survive(folder.write("changed.cdi", b));
            b[at] = 0xFF;
            survive(folder.write("changed.cdi", b));
        }
        // Tracks that are longer than what is in front of the description.
        Bytes shorter(whole.begin() + 4096, whole.end());
        if (version != 0x80000006) { set_little(shorter.data() + shorter.size() - 4, uint32_t(begin - 4096)); }
        std::string error;
        CHECK(!dreamcast::open_disc(folder.write("shorter.cdi", shorter), &error));
        CHECK(contains(error, "longer than the file"));
    }
    CHECK(opened > 100 && refused > 100);
}

TEST_CASE(sheets) {
    const Folder folder("damaged_sheets");
    const Bytes third = boot_area();
    const TestDisc gd = gd_rom(third, noise(2048, 2)), cd = boot_cd(third);
    for (const std::string& path : {write_gdi(folder, gd, 2048), write_cue(folder, gd, 2352, "gd"), write_cue(folder, cd, 2352, "cd")}) {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        CHECK(f != nullptr);
        if (!f) return;
        Bytes text(20000);
        text.resize(std::fread(text.data(), 1, text.size(), f));
        std::fclose(f);
        const std::string name = std::string("changed") + path.substr(path.size() - 4);
        for (size_t size = 0; size < text.size(); size += 3) survive(folder.write(name, Bytes(text.begin(), text.begin() + std::ptrdiff_t(size))));
        uint32_t seed = 7;
        const char kPut[] = " 0999999999999:\"\r\n-A/";
        for (int i = 0; i < 600; ++i) {
            Bytes b = text;
            for (int k = 0; k <= i % 3; ++k) {
                seed = seed * 1664525 + 1013904223;
                b[(seed >> 8) % b.size()] = uint8_t(kPut[(seed >> 4) % (sizeof kPut - 1)]);
            }
            survive(folder.write(name, b));
        }
    }
}

TEST_CASE(messages) {
    const Folder folder("messages");
    std::string error;
    const auto refused = [&](const std::string& name, const std::string& text, const char* why) {
        error.clear();
        CHECK(!dreamcast::open_disc(folder.write(name, text), &error));
        CHECK(contains(error, why));
    };
    folder.write("a.bin", noise(20 * 2352, 1));
    refused("a.gdi", "", "number of tracks");
    refused("a.gdi", "three\n", "number of tracks");
    refused("a.gdi", "0\n", "number of tracks");
    refused("a.gdi", "2\n1 0 4 2048 a.bin 0\n", "there are 1");
    refused("a.gdi", "1\n1 0 4 2048\n", "line 2");
    refused("a.gdi", "1\n1 0 4 2047 a.bin 0\n", "line 2");
    refused("a.gdi", "1\n1 0 4 2048 b.bin 0\n", "b.bin");
    refused("a.gdi", "1\n1 0 4 2048 a.bin 99999999\n", "behind the end");
    refused("a.gdi", "1\n1 0 4 2048 a.bin 0\n", "45000");
    refused("a.gdi", "2\n1 0 4 2048 a.bin 0\n1 45000 4 2048 a.bin 0\n", "track 1");
    refused("a.gdi", "2\n1 45000 4 2048 a.bin 0\n2 45000 4 2048 a.bin 0\n", "track 2");
    refused("a.gdi", std::string("1\0", 2), "text");
    refused("a.cue", "", "no tracks");
    refused("a.cue", "TRACK 01 AUDIO", "before any file");
    refused("a.cue", "FILE a.bin\n", "line 1");
    refused("a.cue", "FILE b.bin BINARY\n", "b.bin");
    refused("a.cue", "FILE a.bin BINARY\nTRACK 01 MODE3/2352\n", "MODE3/2352");
    refused("a.cue", "FILE a.bin BINARY\nTRACK 01 AUDIO\n", "INDEX 01");
    refused("a.cue", "FILE a.bin BINARY\nTRACK 01 AUDIO\nINDEX 01 00:99:00\n", "line 3");
    refused("a.cue", "FILE a.bin BINARY\nTRACK 01 AUDIO\nINDEX 01 10:00:00\n", "");
    refused("a.cue", "FILE a.bin BINARY\nTRACK 01 AUDIO\nINDEX 01 00:00:05\nTRACK 02 AUDIO\nINDEX 01 00:00:05\n", "track 1 is empty");
    refused("a.cue", "FILE a.bin WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n", "WAVE");
    refused("a.cdi", "short", "short");
    refused("a.cdi", std::string(1000, 'x'), "last bytes");
}

TEST_CASE(tracks_that_are_no_disc) {
    const auto made = [](std::vector<TrackImage> tracks, bool gd, const char* why) {
        std::string error;
        CHECK(!dreamcast::disc_from_tracks(std::move(tracks), gd, &error));
        CHECK(contains(error, why));
    };
    TrackImage t;
    t.data = dreamcast::track_data(noise(10 * 2352, 1), 2352);
    t.sectors = 10;
    t.sector_bytes = 2352;
    made({}, false, "no tracks");
    made(std::vector<TrackImage>(100, t), false, "99");
    TrackImage bad = t;
    bad.data = nullptr;
    made({bad}, false, "track 1");
    bad = t, bad.sector_bytes = 2000;
    made({bad}, false, "2000");
    bad = t, bad.audio = true, bad.sector_bytes = 2048;
    made({bad}, false, "sound");
    bad = t, bad.before = 10;
    made({bad}, false, "empty");
    bad = t, bad.first = 20'000'000;
    made({bad}, false, "longer than a disc");
    bad = t, bad.gap = 9'999'999;
    made({bad, bad}, false, "beyond the end");
    bad = t, bad.first = 5, bad.before = 6;
    made({bad}, false, "pause");
    bad = t, bad.first = 1000;
    TrackImage second = t;
    second.first = 900;
    made({bad, second}, false, "track 2 begins at block 750");
    made({t}, true, "45000");
    // One that is longer than its place is cut, and says so in the log.
    bad = t, bad.first = 150, second.first = 155;
    const auto disc = dreamcast::disc_from_tracks({bad, second}, false);
    CHECK(disc && disc->tracks()[0].end == 155 && disc->lead_out(true) == 165);
}

TEST_MAIN_BEGIN
    RUN(cdi_descriptions);
    RUN(sheets);
    RUN(messages);
    RUN(tracks_that_are_no_disc);
TEST_MAIN_END
