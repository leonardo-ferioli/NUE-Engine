// Subchannel Q: made from the tracks, and what .sub, .sbi and images with subcode say instead.
#include "disc_images.hpp"

#include <initializer_list>

using namespace disc_test;

namespace {

using Q = std::vector<uint8_t>;

uint16_t checksum(const uint8_t* q) {                              // CRC-16 of the first ten bytes, by its definition: the remainder of a long division by 11021h, complemented
    uint8_t bytes[12] = {};
    std::copy(q, q + 10, bytes);
    uint32_t rest = 0;
    for (int bit = 0; bit < 96; ++bit) {
        rest = rest << 1 | (bytes[bit / 8] >> (7 - bit % 8) & 1);
        if ((rest & 0x10000) != 0) rest ^= 0x11021;
    }
    return uint16_t(~rest);
}
Q with_checksum(std::initializer_list<uint8_t> ten) { Q q(ten); const uint16_t c = checksum(q.data()); q.push_back(uint8_t(c >> 8)); q.push_back(uint8_t(c)); return q; }
Q q_of(disc::Disc& d, uint32_t sector) { Q q(12, 0xEE); d.read_q(sector, q.data()); return q; }

void check_q(disc::Disc& d, uint32_t sector, std::initializer_list<uint8_t> ten) {
    const Q got = q_of(d, sector), right = with_checksum(ten);
    if (got != right) {
        std::printf("  sector %d:", int(sector));
        for (const uint8_t b : got) std::printf(" %02X", b);
        std::printf(", not");
        for (const uint8_t b : right) std::printf(" %02X", b);
        std::printf("\n");
    }
    CHECK(got == right);
}

// Data of 33 sectors, a pause of 5 and 20 of sound in the file, 150 that are in no file, 4600 of sound: more than a minute.
std::unique_ptr<disc::Disc> three_tracks(const Folder& folder) {
    Bytes bin = raw_image(Contents().image(), 2);
    add(bin, Bytes(25 * 2352, 0));
    folder.write("a.bin", bin);
    folder.write("b.bin", Bytes(4600 * 2352, 1));
    return open_disc(folder.write("a.cue", "FILE a.bin BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\nTRACK 02 AUDIO\nFLAGS DCP PRE\nINDEX 00 00:00:33\nINDEX 01 00:00:38\nINDEX 02 00:00:48\n"
        "FILE b.bin BINARY\nTRACK 03 AUDIO\nPREGAP 00:02:00\nINDEX 01 00:00:00\n"));
}

}  // namespace

TEST_CASE(made_from_the_tracks) {
    const Folder folder("sub1");
    const auto d = three_tracks(folder);
    if (!d) return;
    CHECK(q_of(*d, 0) == Q({0x41, 0x01, 0x01, 0, 0, 0, 0, 0x00, 0x02, 0x00, 0x28, 0x32}));       // whole, with a checksum that was worked out by hand
    check_q(*d, 32, {0x41, 0x01, 0x01, 0, 0, 0x32, 0, 0x00, 0x02, 0x32});
    check_q(*d, 33, {0x31, 0x02, 0x00, 0, 0, 0x04, 0, 0x00, 0x02, 0x33});                        // the pause counts down, and belongs to the track that follows
    check_q(*d, 37, {0x31, 0x02, 0x00, 0, 0, 0x00, 0, 0x00, 0x02, 0x37});
    check_q(*d, 38, {0x31, 0x02, 0x01, 0, 0, 0x00, 0, 0x00, 0x02, 0x38});
    check_q(*d, 47, {0x31, 0x02, 0x01, 0, 0, 0x09, 0, 0x00, 0x02, 0x47});
    check_q(*d, 48, {0x31, 0x02, 0x02, 0, 0, 0x10, 0, 0x00, 0x02, 0x48});                        // index 2: the time of the track goes on
    check_q(*d, 58, {0x01, 0x03, 0x00, 0, 0x01, 0x74, 0, 0x00, 0x02, 0x58});                     // a pause that is in no file
    check_q(*d, 207, {0x01, 0x03, 0x00, 0, 0x00, 0x00, 0, 0x00, 0x04, 0x57});
    check_q(*d, 208, {0x01, 0x03, 0x01, 0, 0x00, 0x00, 0, 0x00, 0x04, 0x58});
    check_q(*d, 208 + 4599, {0x01, 0x03, 0x01, 0x01, 0x01, 0x24, 0, 0x01, 0x06, 0x07});
}

TEST_CASE(before_and_behind) {
    const Folder folder("sub2");
    const auto d = three_tracks(folder);
    if (!d) return;
    check_q(*d, uint32_t(-1), {0x41, 0x01, 0x00, 0, 0, 0x00, 0, 0x00, 0x01, 0x74});              // the two seconds before sector 0
    check_q(*d, uint32_t(-150), {0x41, 0x01, 0x00, 0, 0x01, 0x74, 0, 0x00, 0x00, 0x00});
    CHECK_EQ(d->sectors(), 4808u);
    check_q(*d, 4808, {0x01, 0xAA, 0x01, 0, 0, 0x00, 0, 0x01, 0x06, 0x08});                      // the lead-out, which counts up
    check_q(*d, 4808 + 80, {0x01, 0xAA, 0x01, 0, 0x01, 0x05, 0, 0x01, 0x07, 0x13});
}

TEST_CASE(sub_files) {
    const Folder folder("sub3");
    folder.write("a.bin", raw_image(Contents().image(), 2));
    const Q first = with_checksum({0x41, 1, 1, 0, 0, 0, 0, 0, 2, 0}), wrong = {0x41, 1, 1, 0, 0, 0x16, 0, 0, 2, 0x07, 0x12, 0x34};
    Bytes sub = noise(33 * 96, 3);
    for (size_t s = 0; s < 33; ++s) std::fill_n(sub.begin() + std::ptrdiff_t(s * 96 + 12), 12, uint8_t(0));
    std::copy(first.begin(), first.end(), sub.begin() + 12);
    std::copy(wrong.begin(), wrong.end(), sub.begin() + 5 * 96 + 12);
    folder.write("a.sub", sub);
    if (const auto d = open_disc(folder.name("a.bin"))) {
        CHECK(q_of(*d, 0) == first);
        CHECK(q_of(*d, 5) == wrong);                               // as it is on the disc: the drive sees that it is wrong
        check_q(*d, 6, {0x41, 1, 1, 0, 0, 6, 0, 0, 2, 6});         // nothing was read there
        check_q(*d, 33, {0x41, 0xAA, 1, 0, 0, 0, 0, 0, 2, 0x33});
    }
    // The same with the bits of the eight channels beside each other, as the drive delivers them.
    Bytes mixed(33 * 96, 0);
    for (size_t i = 0; i < mixed.size(); ++i) {
        const size_t sector = i / 96, bit = i % 96;
        for (size_t channel = 0; channel < 8; ++channel) if (sub[sector * 96 + channel * 12 + bit / 8] >> (7 - bit % 8) & 1) mixed[i] = uint8_t(mixed[i] | 0x80 >> channel);
    }
    folder.write("a.sub", mixed);
    if (const auto d = open_disc(folder.name("a.bin"))) {
        CHECK(q_of(*d, 0) == first);
        CHECK(q_of(*d, 5) == wrong);
        check_q(*d, 6, {0x41, 1, 1, 0, 0, 6, 0, 0, 2, 6});
    }
    for (const Bytes& useless : {Bytes(), noise(33 * 96, 11), noise(1000, 12)}) {                // empty, no Q in it, no whole number of sectors
        folder.write("a.sub", useless);
        if (const auto d = open_disc(folder.name("a.bin"))) check_q(*d, 5, {0x41, 1, 1, 0, 0, 5, 0, 0, 2, 5});
    }
}

TEST_CASE(sbi_files) {
    const Folder folder("sub4");
    folder.write("a.bin", raw_image(Contents().image(), 2));
    folder.write("a.cue", "FILE a.bin BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n");
    Bytes sbi = {'S', 'B', 'I', 0};
    add(sbi, {0x00, 0x02, 0x05, 1, 0x41, 1, 1, 0x07, 0, 0x05, 0, 0, 2, 0x04});                   // all ten bytes
    add(sbi, {0x00, 0x02, 0x10, 2, 0x11, 0x22, 0x33});                                          // the time in the track
    add(sbi, {0x00, 0x02, 0x11, 3, 0x44, 0x55, 0x66});                                          // the time on the disc
    folder.write("a.sbi", sbi);
    for (const char* name : {"a.cue", "a.bin"}) {
        const auto d = open_disc(folder.name(name));
        if (!d) continue;
        const auto changed = [&](uint32_t sector, std::initializer_list<uint8_t> ten) {
            const Q q = q_of(*d, sector), right = with_checksum(ten);
            CHECK(std::equal(q.begin(), q.begin() + 10, right.begin()));
            CHECK(q[10] != right[10] || q[11] != right[11]);       // the drive has to see that they are damaged
        };
        changed(5, {0x41, 1, 1, 0x07, 0, 0x05, 0, 0, 2, 0x04});
        changed(10, {0x41, 1, 1, 0x11, 0x22, 0x33, 0, 0, 2, 0x10});
        changed(11, {0x41, 1, 1, 0, 0, 0x11, 0, 0x44, 0x55, 0x66});
        check_q(*d, 4, {0x41, 1, 1, 0, 0, 4, 0, 0, 2, 4});
        check_q(*d, 12, {0x41, 1, 1, 0, 0, 0x12, 0, 0, 2, 0x12});
    }
    for (const Bytes& useless : {Bytes(20, 7), part(sbi, 0, sbi.size() - 1)}) {                  // another file; cut off
        folder.write("a.sbi", useless);
        if (const auto d = open_disc(folder.name("a.cue"))) check_q(*d, 5, {0x41, 1, 1, 0, 0, 5, 0, 0, 2, 5});
    }
}

TEST_CASE(subcode_inside_the_image) {
    const Folder folder("sub5");
    const Bytes raw = raw_image(Contents().image(), 2);
    const Q first = with_checksum({0x41, 1, 1, 0, 0, 0, 0, 0, 2, 0}), wrong = {0x41, 1, 1, 0, 0, 0x99, 0, 0, 2, 0x07, 0x12, 0x34};
    Bytes image;
    for (size_t s = 0; s < 33; ++s) {
        Bytes subcode(96, 0);
        if (s == 0) std::copy(first.begin(), first.end(), subcode.begin() + 12);
        if (s == 7) std::copy(wrong.begin(), wrong.end(), subcode.begin() + 12);
        add(image, part(raw, s * 2352, 2352));
        add(image, subcode);
    }
    const auto d = open_disc(folder.write("a.img", image));
    if (!d) return;
    check_files(*d);
    CHECK(q_of(*d, 0) == first);
    CHECK(q_of(*d, 7) == wrong);
    check_q(*d, 8, {0x41, 1, 1, 0, 0, 8, 0, 0, 2, 8});
}

TEST_MAIN_BEGIN
    RUN(made_from_the_tracks);
    RUN(before_and_behind);
    RUN(sub_files);
    RUN(sbi_files);
    RUN(subcode_inside_the_image);
TEST_MAIN_END
