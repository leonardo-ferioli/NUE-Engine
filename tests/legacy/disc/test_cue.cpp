// Cue sheets: tracks in one file and in several, pauses that the files have and that they do not have, and the ways in which tools and people write the text.
#include "disc_images.hpp"

using namespace disc_test;

namespace {

const Bytes kImage = Contents().image();                           // 33 sectors
const Bytes kSound = noise(20 * 2352, 77);

void check_track(const disc::Disc& d, size_t i, int number, disc::TrackKind kind, uint32_t first, uint32_t sectors) {
    CHECK(i < d.tracks().size());
    if (i >= d.tracks().size()) return;
    const disc::Track& t = d.tracks()[i];
    CHECK_EQ(int(t.number), number);
    CHECK(t.kind == kind);
    CHECK_EQ(t.first, first);
    CHECK_EQ(t.sectors, sectors);
}

Bytes wave(const Bytes& samples, uint32_t rate = 44100, bool with_list = true) {
    Bytes b = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
    add_little(b, 16, 4);
    add_little(b, 1, 2);
    add_little(b, 2, 2);
    add_little(b, rate, 4);
    add_little(b, rate * 4, 4);
    add_little(b, 4, 2);
    add_little(b, 16, 2);
    if (with_list) { add(b, {'L', 'I', 'S', 'T'}); add_little(b, 3, 4); add(b, {1, 2, 3, 0}); }      // an odd length has a byte behind it
    add(b, {'d', 'a', 't', 'a'});
    add_little(b, samples.size(), 4);
    add(b, samples);
    return b;
}

}  // namespace

TEST_CASE(two_tracks_in_one_file) {
    const Folder folder("cue1");
    const Bytes data = raw_image(kImage, 2), pause(5 * 2352, 0);
    Bytes bin = data;
    add(bin, pause);
    add(bin, kSound);
    folder.write("game.bin", bin);
    const auto d = open_disc(folder.write("game.cue", "FILE \"game.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    INDEX 00 00:00:33\n    INDEX 01 00:00:38\n"));
    if (!d) return;
    CHECK_EQ(d->sectors(), 58u);
    CHECK_EQ(d->tracks().size(), size_t(2));
    check_track(*d, 0, 1, disc::TrackKind::mode2, 0, 33);
    check_track(*d, 1, 2, disc::TrackKind::audio, 38, 20);
    check_files(*d);
    CHECK(raw_of(*d, 5) == part(data, 5 * 2352, 2352));
    CHECK(raw_of(*d, 35) == Bytes(2352, 0));                       // the pause, from the file
    CHECK(raw_of(*d, 38) == part(kSound, 0, 2352));
    CHECK(raw_of(*d, 57) == part(kSound, 19 * 2352, 2352));
    CHECK(data_of(*d, 38).empty() && data_of(*d, 34).empty());     // audio has no data
    CHECK(raw_of(*d, 58).empty());
}

TEST_CASE(a_file_for_each_track) {
    const Folder folder("cue2");
    folder.write("t (Track 1).bin", raw_image(kImage, 1));
    Bytes second(3 * 2352, 0);                                     // the pause of the second track is in its file
    add(second, kSound);
    folder.write("t (Track 2).bin", second);
    folder.write("t (Track 3).bin", kSound);
    const auto d = open_disc(folder.write("t.cue",
        "FILE \"t (Track 1).bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
        "FILE \"t (Track 2).bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:00:03\n"
        "FILE \"t (Track 3).bin\" BINARY\n  TRACK 03 AUDIO\n    PREGAP 00:02:00\n    INDEX 01 00:00:00\n    INDEX 02 00:00:10\n    POSTGAP 00:00:04\n"));
    if (!d) return;
    check_track(*d, 0, 1, disc::TrackKind::mode1, 0, 33);
    check_track(*d, 1, 2, disc::TrackKind::audio, 36, 20);
    check_track(*d, 2, 3, disc::TrackKind::audio, 56 + 150, 24);   // the pause that is in no file moves what follows
    CHECK_EQ(d->sectors(), 230u);
    check_files(*d);
    CHECK(raw_of(*d, 55) == part(kSound, 19 * 2352, 2352));
    CHECK(raw_of(*d, 56) == Bytes(2352, 0));
    CHECK(raw_of(*d, 205) == Bytes(2352, 0));
    CHECK(raw_of(*d, 206) == part(kSound, 0, 2352));
    CHECK(raw_of(*d, 217) == part(kSound, 11 * 2352, 2352));       // index 2 is the same track
    CHECK(raw_of(*d, 229) == Bytes(2352, 0));
}

TEST_CASE(sectors_of_other_lengths) {
    const Folder folder("cue3");
    folder.write("data.iso", kImage);
    folder.write("sound.raw", kSound);
    Bytes both = kImage;                                           // two lengths in one file
    add(both, kSound);
    folder.write("both.bin", both);
    if (const auto d = open_disc(folder.write("a.cue", "FILE data.iso BINARY\nTRACK 01 MODE1/2048\nINDEX 01 00:00:00\nFILE sound.raw BINARY\nTRACK 02 AUDIO\nINDEX 01 00:00:00\n"))) {
        check_files(*d);
        check_track(*d, 1, 2, disc::TrackKind::audio, 33, 20);
        const Bytes raw = raw_of(*d, 26);                          // made, as mode 1
        CHECK(raw.size() == 2352 && raw[15] == 1 && raw[14] == 0x26);
        CHECK(part(raw, 16, 2048) == part(kImage, 26 * 2048, 2048));
    }
    if (const auto d = open_disc(folder.write("b.cue", "FILE both.bin BINARY\nTRACK 01 MODE2/2048\nINDEX 01 00:00:00\nTRACK 02 AUDIO\nINDEX 01 00:00:33\n"))) {
        check_files(*d);
        CHECK(raw_of(*d, 33) == part(kSound, 0, 2352));
        CHECK(raw_of(*d, 52) == part(kSound, 19 * 2352, 2352));
        CHECK_EQ(d->sectors(), 53u);
    }
    Bytes form2;
    for (uint32_t i = 0; i < 4; ++i) add(form2, noise(2324, i));
    folder.write("form2.bin", form2);
    if (const auto d = open_disc(folder.write("c.cue", "FILE form2.bin BINARY\nTRACK 01 MODE2/2324\nINDEX 01 00:00:00\n"))) {
        CHECK_EQ(d->sectors(), 4u);
        CHECK(data_of(*d, 2) == part(noise(2324, 2), 0, 2048));
        const Bytes raw = raw_of(*d, 2);
        CHECK(raw.size() == 2352 && raw[15] == 2 && raw[18] == 0x20 && part(raw, 24, 2324) == noise(2324, 2));
    }
    Bytes with_graphics;
    for (size_t i = 0; i < 20; ++i) { add(with_graphics, part(kSound, i * 2352, 2352)); add(with_graphics, Bytes(96, 0xAA)); }
    folder.write("graphics.bin", with_graphics);
    if (const auto d = open_disc(folder.write("d.cue", "FILE graphics.bin BINARY\nTRACK 01 CDG\nINDEX 01 00:00:00\n"))) {
        check_track(*d, 0, 1, disc::TrackKind::audio, 0, 20);
        CHECK(raw_of(*d, 19) == part(kSound, 19 * 2352, 2352));
    }
}

TEST_CASE(sound_files) {
    const Folder folder("cue4");
    Bytes swapped = kSound;
    for (size_t i = 0; i < swapped.size(); i += 2) std::swap(swapped[i], swapped[i + 1]);
    folder.write("big.raw", swapped);
    folder.write("a.wav", wave(kSound));
    folder.write("slow.wav", wave(kSound, 22050));
    folder.write("false.wav", kSound);
    if (const auto d = open_disc(folder.write("a.cue", "FILE big.raw MOTOROLA\nTRACK 01 AUDIO\nINDEX 01 00:00:00\nFILE a.wav WAVE\nTRACK 02 AUDIO\nINDEX 01 00:00:00\n"))) {
        CHECK_EQ(d->sectors(), 40u);
        for (const uint32_t i : {0u, 7u, 19u}) {
            CHECK(raw_of(*d, i) == part(kSound, size_t(i) * 2352, 2352));
            CHECK(raw_of(*d, 20 + i) == part(kSound, size_t(i) * 2352, 2352));
        }
    }
    check_refused(folder.write("b.cue", "FILE slow.wav WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n"), "44100");
    check_refused(folder.write("c.cue", "FILE false.wav WAVE\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n"), "WAVE");
    check_refused(folder.write("d.cue", "FILE a.mp3 MP3\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n"), "MP3");
}

TEST_CASE(the_first_two_seconds) {
    const Folder folder("cue5");
    const Bytes data = raw_image(kImage, 2);
    folder.write("a.bin", data);
    // The pause before the first track is before sector 0 on every disc, and some sheets say it.
    if (const auto d = open_disc(folder.write("a.cue", "FILE a.bin BINARY\nTRACK 01 MODE2/2352\nPREGAP 00:02:00\nINDEX 01 00:00:00\n"))) {
        check_track(*d, 0, 1, disc::TrackKind::mode2, 0, 33);
        check_files(*d);
    }
    Bytes with = raw_image(Bytes(150 * 2048, 0), 2, 0);
    add(with, data);
    folder.write("b.bin", with);
    if (const auto d = open_disc(folder.write("b.cue", "FILE b.bin BINARY\nTRACK 01 MODE2/2352\nINDEX 00 00:00:00\nINDEX 01 00:02:00\n"))) {
        check_track(*d, 0, 1, disc::TrackKind::mode2, 0, 33);
        check_files(*d);
    }
    // Audio has no times in it: what stands before index 1 can be listened to by going back, and is on the disc.
    folder.write("c.bin", kSound);
    if (const auto d = open_disc(folder.write("c.cue", "FILE c.bin BINARY\nTRACK 01 AUDIO\nINDEX 00 00:00:00\nINDEX 01 00:00:05\n"))) {
        check_track(*d, 0, 1, disc::TrackKind::audio, 5, 15);
        CHECK(raw_of(*d, 0) == part(kSound, 0, 2352));
    }
}

TEST_CASE(ways_to_write_a_sheet) {
    const Folder folder("cue6");
    folder.write("My Game.BIN", raw_image(kImage, 2));
    folder.write("discs/deep.bin", raw_image(kImage, 2));
    const char* const kSheets[] = {
        "\xEF\xBB\xBF""FILE \"My Game.BIN\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n",                                     // from Windows
        "file \"my game.bin\" binary\n\ttrack 1 mode2/2352\n\tindex 1 0:0:0",                                                              // other letters, tabs, no end of the last line
        "REM GENRE \"none\"\n; a remark\nCATALOG 0000000000000\nTITLE \"FILE\"\nFILE My Game.BIN BINARY\nTRACK 01 MODE2/2352\nFLAGS DCP 4CH PRE SCMS\nISRC ABCDE1234567\nINDEX 01 00:00:00\n\n\n",
        "FILE \"C:\\Users\\somebody\\discs\\My Game.BIN\" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n",                                 // the path of another machine
        "FILE \"discs\\DEEP.bin\" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n",
        "FILE \"./My Game.BIN\"\nTRACK 01 MODE2/2352\nSOMETHING ELSE\nINDEX 01 00:00:00\n",                                                // no type; a command that nobody knows
    };
    for (const char* sheet : kSheets) if (const auto d = open_disc(folder.write("a.cue", sheet))) check_files(*d);
    // Renamed with its image, and the text was not changed.
    folder.write("renamed.bin", raw_image(kImage, 2));
    if (const auto d = open_disc(folder.write("renamed.CUE", "FILE \"before.bin\" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n"))) check_files(*d);
}

TEST_CASE(sheets_that_are_wrong) {
    const Folder folder("cue7");
    folder.write("a.bin", raw_image(kImage, 2));
    folder.write("b.bin", kSound);
    const auto refused = [&](const std::string& sheet, const char* says) { check_refused(folder.write("x.cue", sheet), says); };
    const std::string file = "FILE a.bin BINARY\n", track = "TRACK 01 MODE2/2352\n", index = "INDEX 01 00:00:00\n";
    refused("", "no track");
    refused("this is something else\nentirely\n", "no track");
    refused(file, "no track");
    refused("FILE nothing.bin BINARY\n" + track + index + "FILE b.bin BINARY\nTRACK 02 AUDIO\n" + index, "nothing.bin");
    refused(file + "TRACK 01 MODE3/2352\n" + index, "line 2");
    refused(file + "TRACK 0 AUDIO\n" + index, "1 to 99");
    refused(file + track + "INDEX 01 00:00:75\n", "line 3");
    refused(file + track + "INDEX 01 00:60:00\n", "line 3");
    refused(file + track + "INDEX 01 0000\n", "line 3");
    refused(file + "\n\nINDEX 01 00:00:00\n", "line 4");
    refused(file + "PREGAP 00:02:00\n", "line 2");
    refused("FILE \"a.bin BINARY\n" + track + index, "line 1");
    refused(track + index, "FILE");
    refused(file + track, "no index 1");
    refused(file + track + "INDEX 00 00:00:00\n", "no index 1");
    refused(file + track + index + "INDEX 03 00:00:10\n", "index 3");
    refused(file + track + index + "TRACK 01 AUDIO\nINDEX 01 00:00:20\n", "do not rise");
    refused(file + track + index + "TRACK 02 AUDIO\nINDEX 01 00:00:34\n", "33 sectors");
    refused(file + track + "INDEX 01 00:00:20\nTRACK 02 AUDIO\nINDEX 01 00:00:10\n", "before it");
    refused(file + track + "INDEX 01 00:00:34\n", "behind the end");
    refused(file + track + index + "TRACK 02 AUDIO\n" + index, "no sectors");                    // the first one has none
    refused("REM SINGLE-DENSITY AREA\n" + file + track + index + "REM HIGH-DENSITY AREA\n", "GD-ROM");
}

TEST_CASE(a_sheet_beside_its_image) {
    const Folder folder("cue8");
    const std::string bin = folder.write("a.bin", raw_image(kImage, 2));
    folder.write("a.cue", "FILE a.bin BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n");
    if (const auto d = open_disc(bin)) {                           // the image alone is one track, and the log says where the sheet is
        CHECK_EQ(d->tracks().size(), size_t(1));
        check_files(*d);
    }
}

TEST_MAIN_BEGIN
    RUN(two_tracks_in_one_file);
    RUN(a_file_for_each_track);
    RUN(sectors_of_other_lengths);
    RUN(sound_files);
    RUN(the_first_two_seconds);
    RUN(ways_to_write_a_sheet);
    RUN(sheets_that_are_wrong);
    RUN(a_sheet_beside_its_image);
TEST_MAIN_END
