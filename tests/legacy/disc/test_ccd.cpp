// CloneCD: .ccd beside an .img of whole sectors, with a .sub of their subchannels.
#include "disc_images.hpp"

using namespace disc_test;

namespace {

const Bytes kImage = Contents().image();                           // 33 sectors
const Bytes kSound = noise(20 * 2352, 78);

std::string entry(int n, const char* point, int control, int plba) {
    char text[200];
    std::snprintf(text, sizeof text, "[Entry %d]\r\nSession=1\r\nPoint=%s\r\nADR=0x01\r\nControl=0x%02x\r\nTrackNo=0\r\nPLBA=%d\r\n", n, point, unsigned(control), plba);
    return text;
}
const std::string kHead = "[CloneCD]\r\nVersion=3\r\n[Disc]\r\nTocEntries=5\r\nSessions=1\r\nDataTracksScrambled=0\r\n[Session 1]\r\nPreGapMode=2\r\n";
const std::string kEntries = entry(0, "0xa0", 4, 4350) + entry(1, "0xa1", 0, 4350) + entry(2, "0xa2", 0, 58) + entry(3, "0x01", 4, 0) + entry(4, "0x02", 0, 38);

Bytes two_tracks() {
    Bytes b = raw_image(kImage, 2);
    add(b, Bytes(5 * 2352, 0));
    add(b, kSound);
    return b;
}

void check_two_tracks(disc::Disc& d) {
    CHECK_EQ(d.sectors(), 58u);
    CHECK_EQ(d.tracks().size(), size_t(2));
    if (d.tracks().size() != 2) return;
    CHECK(d.tracks()[0].kind == disc::TrackKind::mode2 && d.tracks()[0].first == 0);
    CHECK(d.tracks()[1].kind == disc::TrackKind::audio && d.tracks()[1].first == 38 && d.tracks()[1].sectors == 20);
    CHECK(raw_of(d, 38) == part(kSound, 0, 2352));
    check_files(d);
}

}  // namespace

TEST_CASE(with_the_tracks) {
    const Folder folder("ccd1");
    folder.write("a.img", two_tracks());
    if (const auto d = open_disc(folder.write("a.ccd", kHead + kEntries + "[TRACK 1]\r\nMODE=2\r\nINDEX 1=0\r\n[TRACK 2]\r\nMODE=0\r\nINDEX 0=33\r\nINDEX 1=38\r\n"))) {
        check_two_tracks(*d);
        CHECK_EQ(d->tracks()[0].sectors, 33u);
    }
}

TEST_CASE(with_the_table_of_contents_alone) {                      // the first versions wrote no more; what the data is, its sectors say
    const Folder folder("ccd2");
    folder.write("A.IMG", two_tracks());
    if (const auto d = open_disc(folder.write("a.ccd", kHead + kEntries))) {
        check_two_tracks(*d);
        CHECK_EQ(d->tracks()[0].sectors, 38u);                     // nothing says where the pause begins
    }
    folder.write("b.img", raw_image(kImage, 1));
    if (const auto d = open_disc(folder.write("b.ccd", kHead + entry(0, "1", 4, 0)))) CHECK(d->tracks()[0].kind == disc::TrackKind::mode1);
}

TEST_CASE(with_subchannels) {
    const Folder folder("ccd3");
    folder.write("a.img", raw_image(kImage, 2));
    Bytes sub(33 * 96, 0);
    const uint8_t first[12] = {0x41, 1, 1, 0, 0, 0, 0, 0, 2, 0, 0x28, 0x32};
    const uint8_t other[12] = {0x41, 1, 1, 0, 0, 7, 0, 0, 2, 7, 1, 2};                             // with a checksum that is wrong
    std::copy(first, first + 12, sub.begin() + 12);
    std::copy(other, other + 12, sub.begin() + 7 * 96 + 12);
    folder.write("a.sub", sub);
    const auto d = open_disc(folder.write("a.ccd", kHead + entry(0, "0x01", 4, 0)));
    if (!d) return;
    uint8_t q[12];
    d->read_q(0, q);
    CHECK(std::equal(q, q + 12, first));
    d->read_q(7, q);
    CHECK(std::equal(q, q + 12, other));
}

TEST_CASE(sheets_that_are_wrong) {
    const Folder folder("ccd4");
    const auto refused = [&](const std::string& sheet, const char* says) { check_refused(folder.write("a.ccd", sheet), says); };
    refused(kHead + kEntries, "a.img");                            // it is not there yet
    folder.write("a.img", two_tracks());
    refused("[Something]\r\nelse=1\r\n", "CloneCD");
    refused(kHead, "no track");
    refused("[CloneCD]\r\nVersion=3\r\n[Disc]\r\nSessions=2\r\n" + kEntries, "2 sessions");
    refused(kHead + "[Entry 0]\r\nPoint=0x0z\r\n", "is not a number");
    refused(kHead + "[Entry 0]\r\nPoint=1\r\n", "where it begins");
    refused(kHead + entry(0, "1", 4, 0) + entry(1, "2", 0, 400), "58 sectors");
}

TEST_MAIN_BEGIN
    RUN(with_the_tracks);
    RUN(with_the_table_of_contents_alone);
    RUN(with_subchannels);
    RUN(sheets_that_are_wrong);
TEST_MAIN_END
