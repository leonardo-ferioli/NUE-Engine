// One file with the sectors of a disc, in each length that a sector is kept in, and files that are no disc.
#include "disc_images.hpp"

using namespace disc_test;

namespace {

Bytes strip(const Bytes& raw, size_t from, size_t bytes) {         // a part of each whole sector
    Bytes out;
    for (size_t at = 0; at < raw.size(); at += 2352) add(out, part(raw, at + from, bytes));
    return out;
}

}  // namespace

TEST_CASE(iso) {
    const Folder folder("iso");
    const Bytes image = Contents().image();
    const auto d = open_disc(folder.write("a.iso", image));
    if (!d) return;
    CHECK_EQ(d->sectors(), 33u);
    CHECK_EQ(d->tracks().size(), size_t(1));
    CHECK(d->tracks()[0].number == 1 && d->tracks()[0].first == 0 && d->tracks()[0].sectors == 33 && d->tracks()[0].kind == disc::TrackKind::mode2);
    check_files(*d);
    CHECK(data_of(*d, 16) == part(image, 16 * 2048, 2048));
    CHECK(data_of(*d, 33).empty() && raw_of(*d, 33).empty() && data_of(*d, 0xFFFFFFFF).empty());
    // The whole sector is made: 0:02:26, mode 2, form 1, no codes.
    const Bytes raw = raw_of(*d, 26);
    CHECK_EQ(raw.size(), size_t(2352));
    const uint8_t head[24] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0x00, 0x02, 0x26, 2, 0, 0, 8, 0, 0, 0, 8, 0};
    CHECK(raw.size() == 2352 && std::equal(head, head + 24, raw.begin()));
    CHECK(part(raw, 24, 2048) == part(image, 26 * 2048, 2048));
    CHECK(part(raw, 24 + 2048, 280) == Bytes(280, 0));
}

TEST_CASE(whole_sectors) {
    const Folder folder("raw");
    const Bytes image = Contents().image();
    for (const int mode : {1, 2}) for (const char* name : {"a.bin", "b.IMG", "c.iso"}) {
        const Bytes raw = raw_image(image, mode);
        const auto d = open_disc(folder.write(name, raw));
        if (!d) continue;
        CHECK_EQ(d->sectors(), 33u);
        CHECK(d->tracks()[0].kind == (mode == 1 ? disc::TrackKind::mode1 : disc::TrackKind::mode2));
        check_files(*d);
        for (const uint32_t sector : {0u, 26u, 32u}) CHECK(raw_of(*d, sector) == part(raw, size_t(sector) * 2352, 2352));             // as it is in the file
    }
}

TEST_CASE(sectors_without_pattern_and_header) {
    const Folder folder("2336");
    const Bytes raw = raw_image(Contents().image(), 2);
    const auto d = open_disc(folder.write("a.bin", strip(raw, 16, 2336)));
    if (!d) return;
    CHECK_EQ(d->sectors(), 33u);
    check_files(*d);
    CHECK(raw_of(*d, 26) == part(raw, 26 * 2352, 2352));           // both are made again
}

TEST_CASE(sectors_with_their_subcode) {
    const Folder folder("2448");
    const Bytes raw = raw_image(Contents().image(), 2);
    Bytes with;
    for (size_t at = 0; at < raw.size(); at += 2352) { add(with, part(raw, at, 2352)); add(with, Bytes(96, 0)); }
    const auto d = open_disc(folder.write("a.bin", with));
    if (!d) return;
    CHECK_EQ(d->sectors(), 33u);
    check_files(*d);
    CHECK(raw_of(*d, 32) == part(raw, 32 * 2352, 2352));
}

TEST_CASE(images_that_begin_before_sector_0) {
    const Folder folder("leadin");
    const Bytes image = Contents().image(), raw = raw_image(image, 2);
    Bytes with_pause = raw_image(Bytes(150 * 2048, 0), 2, 0);      // 0:00:00 to 0:01:74
    add(with_pause, raw);
    if (const auto d = open_disc(folder.write("raw.bin", with_pause))) {
        CHECK_EQ(d->sectors(), 33u);
        CHECK_EQ(d->tracks()[0].first, 0u);
        check_files(*d);
        CHECK(raw_of(*d, 0) == part(raw, 0, 2352));
    }
    Bytes flat(150 * 2048, 0);
    add(flat, image);
    if (const auto d = open_disc(folder.write("flat.iso", flat))) {
        CHECK_EQ(d->sectors(), 33u);
        check_files(*d);
    }
    // Headers that all say the same time mean nothing.
    Bytes no_times;
    for (size_t i = 0; i < 33; ++i) add(no_times, raw_sector(image.data() + i * 2048, 0, 2));
    if (const auto d = open_disc(folder.write("no_times.bin", no_times))) {
        CHECK_EQ(d->sectors(), 33u);
        check_files(*d);
    }
}

TEST_CASE(an_image_that_ends_in_a_sector) {
    const Folder folder("cut");
    const Bytes image = Contents().image();
    const auto d = open_disc(folder.write("a.iso", part(image, 0, image.size() - 2047)));
    if (!d) return;
    CHECK_EQ(d->sectors(), 33u);
    check_files(*d);                                               // the one byte of Z.BIN in the last sector is there
}

TEST_CASE(options_change_nothing_that_is_read) {
    const Folder folder("options");
    const std::string path = folder.write("a.bin", raw_image(Contents().image(), 2));
    for (const uint32_t read_ahead : {0u, 1u, 4096u, 5000u, 1u << 20}) {
        disc::OpenOptions options;
        options.read_ahead = read_ahead;
        std::string error;
        const auto d = disc::open(path, &error, options);
        CHECK(d != nullptr);
        if (d) check_files(*d);
    }
}

TEST_CASE(form_2_and_damaged_sectors) {
    const Bytes data = noise(2324, 5);
    Bytes raw = raw_sector(data.data(), 150, 2, true);
    add(raw, raw_sector(data.data(), 151, 1));                     // mode 1 in a track of mode 2: the header counts
    add(raw, Bytes(2352, 0));                                      // nothing at all
    const auto d = disc::from_memory(raw, 2352);
    CHECK(d && d->sectors() == 3 && d->tracks()[0].kind == disc::TrackKind::mode2);
    if (!d) return;
    CHECK(data_of(*d, 0) == part(data, 0, 2048));
    CHECK(data_of(*d, 1) == part(data, 0, 2048));
    CHECK(data_of(*d, 2).empty());
    CHECK(raw_of(*d, 2) == Bytes(2352, 0));
}

TEST_CASE(from_memory) {
    const Bytes image = Contents().image();
    if (const auto d = disc::from_memory(raw_image(image, 1), 2352)) check_files(*d);
    else CHECK(false);
    const Bytes sound = noise(3 * 2352, 8);
    const auto audio = disc::from_memory(sound, 2352);
    CHECK(audio && audio->tracks()[0].kind == disc::TrackKind::audio && audio->sectors() == 3);
    if (audio) CHECK(data_of(*audio, 1).empty() && raw_of(*audio, 1) == part(sound, 2352, 2352));
    CHECK(!disc::from_memory(image, 2336));
    CHECK(!disc::from_memory({}, 2048));
}

TEST_CASE(files_that_are_no_disc) {
    const Folder folder("refused");
    const auto with = [](const char* begin, size_t length) { Bytes b(100000, 0); std::memcpy(b.data(), begin, length); return b; };
    check_refused(folder.name("not_there.iso"), "no such file");
    check_refused(folder.write("empty.iso", Bytes()), "empty");
    check_refused(folder.write("noise.iso", noise(100000, 4)), "volume descriptor");
    check_refused(folder.write("noise.bin", noise(100000, 4)), ".cue");
    check_refused(folder.write("a.chd", with("MComprHD", 8)), "MAME");
    check_refused(folder.write("b.iso", with("MComprHD", 8)), "MAME");                           // by what it is, not by its name
    check_refused(folder.write("a.zso", with("ZISO", 4)), "LZ4");
    check_refused(folder.write("a.dax", with("DAX\0", 4)), ".dax");
    check_refused(folder.write("a.ecm", with("ECM\0", 4)), ".ecm");
    check_refused(folder.write("a.mds", with("MEDIA DESCRIPTOR", 16)), "Alcohol");
    check_refused(folder.write("a.zip", with("PK\3\4", 4)), "archive");
    check_refused(folder.write("false.chd", noise(5000, 1)), "is none");
    check_refused(folder.write("false.cso", noise(5000, 1)), "is none");
    check_refused(folder.write("a.txt", std::string("no disc at all")), "no form of a disc");
    check_refused(folder.write("short.iso", std::string("x")), "volume descriptor");
    Bytes package = with("\0PBP", 4);
    package[36] = 0x40;
    check_refused(folder.write("a.pbp", package), "a program");
    std::memcpy(package.data() + 0x40, "NPUMDIMG", 8);
    check_refused(folder.write("b.pbp", package), "encrypted");
    std::memcpy(package.data() + 0x40, "PSISOIMG", 8);
    check_refused(folder.write("c.pbp", package), "PlayStation");
    CHECK(!disc::open(folder.name("not_there.iso"), nullptr));     // nobody wants to know why
    CHECK(!disc::open("", nullptr));
}

TEST_MAIN_BEGIN
    RUN(iso);
    RUN(whole_sectors);
    RUN(sectors_without_pattern_and_header);
    RUN(sectors_with_their_subcode);
    RUN(images_that_begin_before_sector_0);
    RUN(an_image_that_ends_in_a_sector);
    RUN(options_change_nothing_that_is_read);
    RUN(form_2_and_damaged_sectors);
    RUN(from_memory);
    RUN(files_that_are_no_disc);
TEST_MAIN_END
