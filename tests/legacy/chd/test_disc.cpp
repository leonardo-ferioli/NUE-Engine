// An image as a disc: where the tracks and their pauses lie, data and whole sectors of every type of track, subchannel Q made from the tracks, taken from files beside the image or from the image, and what is no disc.
#include "chd_writer.hpp"

#include "nue_legacy/chd/chd.hpp"
#include "subchannel.hpp"

#include <algorithm>
#include <initializer_list>

namespace chd = nue::legacy::chd;
namespace disc = nue::legacy::disc;
using namespace chd_test;

namespace {

std::unique_ptr<disc::Disc> open(const std::string& path) {
    std::string error;
    auto d = chd::open_disc(path, &error);
    CHECK_STR(error.c_str(), "");
    CHECK(d != nullptr);
    return d;
}
std::string refused(const std::string& path) {
    std::string error;
    CHECK(chd::open_disc(path, &error) == nullptr);
    return error;
}
Record track(int number, const std::string& type, uint32_t frames, uint32_t pregap = 0, const std::string& pregap_type = "MODE1", uint32_t postgap = 0, const std::string& subcode = "NONE") {
    return line("CHT2", "TRACK:" + std::to_string(number) + " TYPE:" + type + " SUBTYPE:" + subcode + " FRAMES:" + std::to_string(frames) + " PREGAP:" + std::to_string(pregap) + " PGTYPE:" + pregap_type +
                            " PGSUB:NONE POSTGAP:" + std::to_string(postgap));
}
// `bytes` bytes that say where they come from.
Bytes content(uint32_t number, uint32_t bytes) {
    Bytes b;
    for (uint32_t i = 0; i < bytes; ++i) b.push_back(uint8_t(number * 59 + i * 3 + (i >> 8)));
    return b;
}
// One unit of the image: what is kept of a sector, then 96 bytes of subcode or zeros.
void put_unit(Bytes& image, const Bytes& kept, const Bytes& subcode = {}) {
    Bytes unit = kept;
    add(unit, subcode);
    unit.resize(kFrame, 0);
    add(image, unit);
}
Bytes data(disc::Disc& d, uint32_t sector) {
    Bytes b(2048, 0xEE);
    CHECK(d.read_data(sector, b.data()));
    return b;
}
Bytes raw(disc::Disc& d, uint32_t sector) {
    Bytes b(2352, 0xEE);
    CHECK(d.read_raw(sector, b.data()));
    return b;
}
// Q as it must be: ten bytes, and the checksum by its definition.
Bytes q(std::initializer_list<int> ten) {
    Bytes b;
    for (const int v : ten) b.push_back(uint8_t(v));
    put(b, ~crc_high_first(b.data(), 10, 16, 0x1021, 0) & 0xFFFF, 2);
    return b;
}
Bytes read_q(disc::Disc& d, uint32_t sector) {
    Bytes b(12, 0xEE);
    d.read_q(sector, b.data());
    return b;
}
// The 96 bytes of a sector as the disc has them: Q in bit 6, and something in the other channels that must not count.
Bytes interleaved(const Bytes& twelve) {
    Bytes b;
    for (int i = 0; i < 96; ++i) b.push_back(uint8_t((twelve[size_t(i / 8)] >> (7 - i % 8) & 1) << 6 | (i % 3 ? 0x80 : 0x15)));
    return b;
}

}  // namespace

TEST_CASE(a_disc_of_every_kind_of_pause) {
    // 1: data, 5 sectors. 2: audio whose pause of 3 is in the image, 4 after it, and 2 of silence at its end that are not. 3: audio after a pause of 150 that the image leaves out. 4: data after one of 10.
    const Folder folder;
    Bytes image;
    for (uint32_t n = 0; n < 5; ++n) put_unit(image, mode1_sector(0, 2, uint8_t(n), uint8_t(0x20 + n)));
    for (uint32_t n = 5; n < 8; ++n) put_unit(image, {});
    for (uint32_t n = 0; n < 7; ++n) put_unit(image, content(100 + n, 2352));
    put_unit(image, {});
    for (uint32_t n = 0; n < 6; ++n) put_unit(image, content(200 + n, 2352));
    for (uint32_t n = 6; n < 8; ++n) put_unit(image, {});
    for (uint32_t n = 0; n < 4; ++n) put_unit(image, content(300 + n, 2048));
    const auto d = open(folder.write("a.chd", plain_image(image, kHunk, kFrame, {track(1, "MODE1_RAW", 5), track(2, "AUDIO", 7, 3, "VAUDIO", 2), track(3, "AUDIO", 6, 150), track(4, "MODE1", 4, 10)})));
    if (!d) return;

    struct { disc::TrackKind kind; uint32_t first, sectors; } const expected[] = {
        {disc::TrackKind::mode1, 0, 5}, {disc::TrackKind::audio, 8, 6}, {disc::TrackKind::audio, 164, 6}, {disc::TrackKind::mode1, 180, 4}};
    CHECK_EQ(d->tracks().size(), size_t(4));
    for (size_t i = 0; i < 4 && i < d->tracks().size(); ++i) {
        CHECK_EQ(size_t(d->tracks()[i].number), i + 1);
        CHECK(d->tracks()[i].kind == expected[i].kind);
        CHECK_EQ(d->tracks()[i].first, expected[i].first);
        CHECK_EQ(d->tracks()[i].sectors, expected[i].sectors);
    }
    CHECK_EQ(d->sectors(), 184u);

    CHECK(data(*d, 3) == Bytes(2048, 0x23));
    CHECK(raw(*d, 3) == mode1_sector(0, 2, 3, 0x23));
    // Audio in the order of the disc: the image has the bytes of each sample exchanged.
    const auto samples = [](uint32_t n) { Bytes b = content(n, 2352); for (size_t i = 0; i < b.size(); i += 2) std::swap(b[i], b[i + 1]); return b; };
    CHECK(raw(*d, 5) == samples(100));                             // the pause that the image has
    CHECK(raw(*d, 7) == samples(102));
    CHECK(raw(*d, 8) == samples(103));
    CHECK(raw(*d, 11) == samples(106));
    CHECK(raw(*d, 12) == Bytes(2352, 0));                          // the two at the end
    CHECK(raw(*d, 13) == Bytes(2352, 0));
    CHECK(raw(*d, 14) == Bytes(2352, 0));                          // the pause that it leaves out
    CHECK(raw(*d, 163) == Bytes(2352, 0));
    CHECK(raw(*d, 164) == samples(200));
    CHECK(raw(*d, 169) == samples(205));
    CHECK(raw(*d, 170) == mode1_sector(0x00, 0x04, 0x20, 0));      // sector 170 is 320 frames from the beginning: a sector of the last track's kind, without data
    CHECK(data(*d, 179) == Bytes(2048, 0));
    CHECK(data(*d, 180) == content(300, 2048));
    CHECK(data(*d, 183) == content(303, 2048));
    const Bytes last = raw(*d, 183);
    CHECK(slice(last, 12, 4) == (Bytes{0x00, 0x04, 0x33, 0x01}));
    CHECK(slice(last, 16, 2048) == content(303, 2048));
    CHECK_EQ(little(&last[2064]), sector_check(&last[0], 2064));
    CHECK(correction_is_right(last.data()));

    uint8_t out[2352];
    CHECK(!d->read_data(8, out));                                  // audio has no data
    CHECK(!d->read_data(20, out));                                 // nor has its pause
    CHECK(!d->read_data(184, out));
    CHECK(!d->read_raw(184, out));
    CHECK(!d->read_raw(0xFFFFFFFF, out));

    // Control and 1; track; index; time in the track; 0; time on the disc.
    CHECK(read_q(*d, 0) == q({0x41, 0x01, 0x01, 0, 0, 0, 0, 0x00, 0x02, 0x00}));
    CHECK(read_q(*d, 4) == q({0x41, 0x01, 0x01, 0, 0, 4, 0, 0x00, 0x02, 0x04}));
    CHECK(read_q(*d, 5) == q({0x01, 0x02, 0x00, 0, 0, 2, 0, 0x00, 0x02, 0x05}));                                // the pause counts down to 0
    CHECK(read_q(*d, 7) == q({0x01, 0x02, 0x00, 0, 0, 0, 0, 0x00, 0x02, 0x07}));
    CHECK(read_q(*d, 8) == q({0x01, 0x02, 0x01, 0, 0, 0, 0, 0x00, 0x02, 0x08}));
    CHECK(read_q(*d, 13) == q({0x01, 0x02, 0x01, 0, 0, 5, 0, 0x00, 0x02, 0x13}));
    CHECK(read_q(*d, 14) == q({0x01, 0x03, 0x00, 0, 1, 0x74, 0, 0x00, 0x02, 0x14}));
    CHECK(read_q(*d, 164) == q({0x01, 0x03, 0x01, 0, 0, 0, 0, 0x00, 0x04, 0x14}));
    CHECK(read_q(*d, 175) == q({0x41, 0x04, 0x00, 0, 0, 4, 0, 0x00, 0x04, 0x25}));
    CHECK(read_q(*d, 184) == q({0x41, 0xAA, 0x01, 0, 0, 0, 0, 0x00, 0x04, 0x34}));                              // what follows the last track
    CHECK(read_q(*d, 260) == q({0x41, 0xAA, 0x01, 0, 1, 0x01, 0, 0x00, 0x05, 0x35}));
}

TEST_CASE(modes_of_data) {
    const Folder folder;
    Bytes image;
    for (uint32_t n = 0; n < 4; ++n) put_unit(image, content(10 + n, 2048));
    for (uint32_t n = 0; n < 4; ++n) { Bytes b{0, 0, 8, 0, 0, 0, 8, 0}; add(b, content(20 + n, 2328)); put_unit(image, b); }
    for (uint32_t n = 0; n < 4; ++n) { Bytes b(2352, 0); b[15] = 2; const Bytes c = content(30 + n, 2328); std::copy(c.begin(), c.end(), b.begin() + 24); put_unit(image, b); }
    for (uint32_t n = 0; n < 4; ++n) put_unit(image, content(40 + n, 2324));
    const auto d = open(folder.write("a.chd", plain_image(image, kHunk, kFrame, {track(1, "MODE2_FORM1", 4), track(2, "MODE2_FORM_MIX", 4), track(3, "MODE2_RAW", 4, 5), track(4, "MODE2_FORM2", 4)})));
    if (!d) return;
    for (const disc::Track& t : d->tracks()) CHECK(t.kind == disc::TrackKind::mode2);
    CHECK(data(*d, 1) == content(11, 2048));
    CHECK(data(*d, 6) == slice(content(22, 2328), 0, 2048));
    CHECK(data(*d, 8) == Bytes(2048, 0));                          // the pause
    CHECK(data(*d, 13) == slice(content(30, 2328), 0, 2048));
    CHECK(data(*d, 20) == slice(content(43, 2324), 0, 2048));
    const Bytes form1 = raw(*d, 1);
    CHECK(slice(form1, 12, 12) == (Bytes{0x00, 0x02, 0x01, 0x02, 0, 0, 8, 0, 0, 0, 8, 0}));
    CHECK(slice(form1, 24, 2048) == content(11, 2048));
    CHECK_EQ(little(&form1[2072]), sector_check(&form1[16], 2056));
    CHECK(correction_is_right(form1.data()));
    const Bytes mixed = raw(*d, 6);
    CHECK(slice(mixed, 12, 8) == (Bytes{0x00, 0x02, 0x06, 0x02, 0, 0, 8, 0}));
    CHECK(slice(mixed, 24, 2328) == content(22, 2328));
    const Bytes pause = raw(*d, 8);
    CHECK(slice(pause, 12, 8) == (Bytes{0x00, 0x02, 0x08, 0x02, 0, 0, 0x20, 0}));
    CHECK(slice(raw(*d, 13), 24, 2328) == content(30, 2328));
    CHECK(slice(raw(*d, 20), 24, 2324) == content(43, 2324));
}

TEST_CASE(the_two_seconds_before_a_disc) {
    // Some descriptions name the two seconds that every disc begins with, others a pause that comes after them.
    const Folder folder;
    Bytes image;
    for (uint32_t n = 0; n < 8; ++n) put_unit(image, content(n, 2048));
    struct { uint32_t pregap; const char* type; uint32_t first, sectors; } const cases[] = {{0, "MODE1", 0, 8}, {150, "MODE1", 0, 8}, {32, "MODE1", 32, 40}, {182, "MODE1", 182, 190}, {3, "VMODE1", 3, 8}};
    for (const auto& c : cases) {
        const auto d = open(folder.write("a.chd", plain_image(image, kHunk, kFrame, {track(1, "MODE1", 8, c.pregap, c.type)})));
        if (!d) continue;
        CHECK_EQ(d->tracks()[0].first, c.first);
        CHECK_EQ(d->sectors(), c.sectors);
        CHECK(data(*d, c.first) == content(c.type[0] == 'V' ? c.pregap : 0, 2048));
    }
}

TEST_CASE(a_dvd) {
    const Folder folder;
    const Bytes image = content(1, 2048 * 10);
    const auto d = open(folder.write("a.chd", plain_image(image, 4096, 2048, {{"DVD ", {0}}})));
    if (!d) return;
    CHECK_EQ(d->sectors(), 10u);
    CHECK_EQ(d->tracks().size(), size_t(1));
    CHECK(data(*d, 9) == slice(image, 9 * 2048, 2048));
    CHECK(slice(raw(*d, 9), 24, 2048) == slice(image, 9 * 2048, 2048));
    CHECK(read_q(*d, 3) == Bytes(12, 0));
}

TEST_CASE(an_sbi_beside_the_image) {
    const Folder folder;
    Bytes image;
    for (uint32_t n = 0; n < 16; ++n) put_unit(image, content(n, 2048));
    const std::string path = folder.write("game.chd", plain_image(image, kHunk, kFrame, {track(1, "MODE1", 16)}));
    Bytes sbi{'S', 'B', 'I', 0};
    add(sbi, {0x00, 0x02, 0x05, 1, 0x41, 0x01, 0x01, 0x07, 0x06, 0x05, 0x00, 0x23, 0x08, 0x05});                // all of it
    add(sbi, {0x00, 0x02, 0x10, 2, 0x11, 0x22, 0x33});             // the time in the track
    add(sbi, {0x00, 0x02, 0x15, 3, 0x44, 0x55, 0x66});             // the time on the disc
    folder.write("game.sbi", sbi);
    const auto d = open(path);
    if (!d) return;
    const auto ten = [&](uint32_t sector) { return slice(read_q(*d, sector), 0, 10); };
    CHECK(ten(5) == (Bytes{0x41, 0x01, 0x01, 0x07, 0x06, 0x05, 0x00, 0x23, 0x08, 0x05}));
    CHECK(ten(10) == (Bytes{0x41, 0x01, 0x01, 0x11, 0x22, 0x33, 0x00, 0x00, 0x02, 0x10}));
    CHECK(ten(15) == (Bytes{0x41, 0x01, 0x01, 0x00, 0x00, 0x15, 0x00, 0x44, 0x55, 0x66}));
    for (uint32_t n = 0; n < 18; ++n) CHECK_EQ(chd::q_is_right(read_q(*d, n).data()), n != 5 && n != 10 && n != 15);
    CHECK(read_q(*d, 6) == q({0x41, 0x01, 0x01, 0, 0, 6, 0, 0x00, 0x02, 0x06}));

    // One that is cut short is left out as a whole.
    sbi.pop_back();
    folder.write("game.sbi", sbi);
    const auto again = open(path);
    if (again) CHECK(read_q(*again, 5) == q({0x41, 0x01, 0x01, 0, 0, 5, 0, 0x00, 0x02, 0x05}));
}

TEST_CASE(a_sub_beside_the_image) {
    const Folder folder;
    Bytes image, sub;
    for (uint32_t n = 0; n < 8; ++n) put_unit(image, content(n, 2048));
    for (uint32_t n = 0; n < 6; ++n) for (uint32_t i = 0; i < 96; ++i) sub.push_back(uint8_t(n * 100 + i));     // P 12 bytes, Q 12, and the other six
    const std::string path = folder.write("game.chd", plain_image(image, kHunk, kFrame, {track(1, "MODE1", 8)}));
    folder.write("game.sub", sub);
    {
        const auto d = open(path);
        if (!d) return;
        CHECK(read_q(*d, 0) == slice(sub, 12, 12));
        CHECK(read_q(*d, 5) == slice(sub, 5 * 96 + 12, 12));
        CHECK(read_q(*d, 6) == q({0x41, 0x01, 0x01, 0, 0, 6, 0, 0x00, 0x02, 0x06}));                            // beyond the file's end
    }
    sub.push_back(0);
    folder.write("game.sub", sub);
    const auto d = open(path);
    if (d) CHECK(read_q(*d, 0) == q({0x41, 0x01, 0x01, 0, 0, 0, 0, 0x00, 0x02, 0x00}));
}

TEST_CASE(subcode_in_the_image) {
    // Sector 0: a Q that is right, of index 2, which the tracks do not know. 1: one that is not. 2: none.
    const Folder folder;
    const Bytes own = q({0x01, 0x01, 0x02, 0, 0, 0, 0, 0x00, 0x02, 0x00});
    Bytes broken = own;
    broken[11] ^= 1;
    Bytes image;
    put_unit(image, content(0, 2352), interleaved(own));
    put_unit(image, content(1, 2352), interleaved(broken));
    put_unit(image, content(2, 2352));
    put_unit(image, content(3, 2352));
    const Bytes made = q({0x01, 0x01, 0x01, 0, 0, 0, 0, 0x00, 0x02, 0x00});
    for (const std::string subcode : {"RW_RAW", "RW", "NONE"}) {
        const auto d = open(folder.write("a.chd", plain_image(image, kHunk, kFrame, {track(1, "AUDIO", 4, 0, "MODE1", 0, subcode)})));
        if (!d) continue;
        CHECK(read_q(*d, 0) == (subcode == "RW_RAW" ? own : made));
        CHECK(read_q(*d, 1) == q({0x01, 0x01, 0x01, 0, 0, 1, 0, 0x00, 0x02, 0x01}));
        CHECK(read_q(*d, 2) == q({0x01, 0x01, 0x01, 0, 0, 2, 0, 0x00, 0x02, 0x02}));
    }
}

TEST_CASE(images_that_are_no_disc) {
    const Folder folder;
    const Bytes image(8 * kFrame, 1);
    CHECK(contains(refused(folder.write("a.chd", plain_image(image, kHunk, kFrame, {line("CHGD", "TRACK:1 TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:8 PAD:0 PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0")}))), "GD-ROM"));
    CHECK(contains(refused(folder.write("a.chd", plain_image(image, kHunk, kFrame, {track(1, "AUDIO", 0)}))), "empty"));
    CHECK(contains(refused(folder.name("nothing.chd")), "cannot open"));
}

TEST_MAIN_BEGIN
    RUN(a_disc_of_every_kind_of_pause);
    RUN(modes_of_data);
    RUN(the_two_seconds_before_a_disc);
    RUN(a_dvd);
    RUN(an_sbi_beside_the_image);
    RUN(a_sub_beside_the_image);
    RUN(subcode_in_the_image);
    RUN(images_that_are_no_disc);
TEST_MAIN_END
