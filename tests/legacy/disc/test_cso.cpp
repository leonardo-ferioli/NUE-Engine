// .cso: stored and compressed blocks, shifted offsets, other sizes of a block, and damaged files.
#include "cso_writer.hpp"

using namespace disc_test;

namespace {

const Bytes kImage = Contents().image();                           // 33 sectors

void set_word(Bytes& file, size_t at, uint32_t v) { for (size_t i = 0; i < 4; ++i) file[at + i] = uint8_t(v >> 8 * i); }

}  // namespace

TEST_CASE(a_stream_written_by_hand) {
    // 2048 times 'A': the literal, seven copies of 258 and one of 241 from the byte before, the end.
    const Bytes stream = {0x73, 0x1C, 0x05, 0xA3, 0x60, 0x14, 0x8C, 0x82, 0x51, 0x30, 0x0A, 0x46, 0xC1, 0x88, 0x03, 0x00, 0x16};
    Contents contents;
    contents.files = {{"DATA/A.BIN", Bytes(2048, 'A')}};
    Bytes image = contents.image();                                // the file is its last sector
    Bytes file = make_cso(image, {Blocks::stored});
    file.resize(file.size() - 2048);                               // that block again, compressed
    const size_t word = 24 + (image.size() / 2048 - 1) * 4;
    file[word + 3] = uint8_t(file[word + 3] & 0x7F);
    add(file, stream);
    set_word(file, word + 4, uint32_t(file.size()));
    const Folder folder("cso0");
    if (const auto d = open_disc(folder.write("a.cso", file))) check_files(*d, contents);
}

TEST_CASE(every_way_of_storing_blocks) {
    const Folder folder("cso1");
    for (const Blocks blocks : {Blocks::stored, Blocks::packed, Blocks::shorter}) for (const uint32_t block_bytes : {2048u, 4096u, 32768u}) for (const uint8_t shift : {0, 3, 11}) {
        const auto d = open_disc(folder.write("a.cso", make_cso(kImage, {blocks, block_bytes, shift, 1})));
        if (!d) continue;
        CHECK_EQ(d->sectors(), 33u);
        check_files(*d);
        CHECK(data_of(*d, 32) == part(kImage, 32 * 2048, 2048));   // in blocks of 4096 and more the last one is not full
        CHECK(data_of(*d, 33).empty());
    }
}

TEST_CASE(other_images_inside) {
    const Folder folder("cso2");
    const Bytes raw = raw_image(kImage, 2);                        // sectors that lie across the blocks
    if (const auto d = open_disc(folder.write("raw.cso", make_cso(raw)))) {
        CHECK_EQ(d->sectors(), 33u);
        check_files(*d);
        CHECK(raw_of(*d, 32) == part(raw, 32 * 2352, 2352));
    }
    if (const auto d = open_disc(folder.write("named.iso", make_cso(kImage, {Blocks::shorter, 2048, 0, 0})))) check_files(*d);          // it is known by what it is
}

TEST_CASE(few_blocks_in_memory) {
    const Folder folder("cso3");
    const std::string path = folder.write("a.cso", make_cso(kImage));
    for (const uint32_t cached : {0u, 1u, 2u, 0xFFFFFFFFu}) {
        disc::OpenOptions options;
        options.cached_blocks = cached;
        std::string error;
        const auto d = disc::open(path, &error, options);
        CHECK(d != nullptr);
        if (!d) continue;
        check_files(*d);
        for (uint32_t i = 0; i < 100; ++i) { const uint32_t s = i * 7 % 33; CHECK(data_of(*d, s) == part(kImage, size_t(s) * 2048, 2048)); }
    }
}

TEST_CASE(a_damaged_block) {
    const Folder folder("cso4");
    Bytes file = make_cso(kImage, {Blocks::packed});
    const uint32_t begin = little(file.data() + 24 + 27 * 4, 4), end = little(file.data() + 24 + 28 * 4, 4);
    std::fill(file.begin() + begin, file.begin() + end, uint8_t(0xFF));                          // a kind of block that Deflate does not have
    const auto d = open_disc(folder.write("a.cso", file));
    if (!d) return;
    CHECK(data_of(*d, 27).empty() && raw_of(*d, 27).empty());
    CHECK(data_of(*d, 26) == part(kImage, 26 * 2048, 2048));       // the others are not touched by it
    CHECK(data_of(*d, 28) == part(kImage, 28 * 2048, 2048));
    CHECK(data_of(*d, 27).empty());
    disc::FileSystem files;
    Bytes out;
    CHECK(files.mount(*d, nullptr) && !files.read_all("DATA/A.BIN", &out));
    CHECK(out == part(noise(5000, 1), 0, 2048));
    // A stream that ends too early: one byte, where 2048 belong.
    file = make_cso(kImage, {Blocks::packed});
    const Bytes one = FixedDeflate::pack({7});
    std::copy(one.begin(), one.end(), file.begin() + begin);
    if (const auto short_one = open_disc(folder.write("b.cso", file))) CHECK(data_of(*short_one, 27).empty());
}

TEST_CASE(files_that_are_refused) {
    const Folder folder("cso5");
    const Bytes good = make_cso(kImage, {Blocks::stored});
    const auto refused = [&](const Bytes& file, const char* says) { check_refused(folder.write("x.cso", file), says); };
    refused(part(good, 0, 10), "cut off");
    refused(part(good, 0, 100), "index");
    refused(part(good, 0, good.size() - 1), "cut off");
    Bytes file = good;
    file[20] = 2;
    refused(file, "version 2");
    file = good;
    set_word(file, 16, 1000);
    refused(file, "blocks of 1000");
    file = good;
    set_word(file, 16, 0);
    refused(file, "blocks of 0");
    file = good;
    std::fill(file.begin() + 8, file.begin() + 16, uint8_t(0));
    refused(file, "header");
    file = good;
    std::fill(file.begin() + 8, file.begin() + 16, uint8_t(0xFF)); // more blocks than the file has bytes
    refused(file, "index");
    file = good;
    set_word(file, 24 + 5 * 4, 24 | 0x80000000u);                  // block 5 lies in the index
    refused(file, "block 4");
    file = good;
    set_word(file, 24, 0x80000000u);
    refused(file, "block 0");
    file = good;
    set_word(file, 24 + 9 * 4, 0xFFFFFFFFu);
    refused(file, "block 8");
    refused(make_cso(noise(10 * 2048, 6)), "volume descriptor");   // well packed, and no disc
}

TEST_MAIN_BEGIN
    RUN(a_stream_written_by_hand);
    RUN(every_way_of_storing_blocks);
    RUN(other_images_inside);
    RUN(few_blocks_in_memory);
    RUN(a_damaged_block);
    RUN(files_that_are_refused);
TEST_MAIN_END
