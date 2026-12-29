// The order of a CD's boot file, and when it is undone. The scrambler is the test's own (loader_disc.hpp); the small orders were worked out by hand, the large one with a model in another language.
#include "loader_disc.hpp"

#include "nue_legacy/dreamcast/loader/program.hpp"

using namespace loader_test;
using dreamcast::BootFile;
using dreamcast::BootOrder;

TEST_CASE(orders_worked_out_by_hand) {
    // 4 pieces: the generator gives 17081, 21070, 12495. In the file: 0 3 2 1. Then 7 pieces: a part of 4, one of 2 and one of 1.
    const struct { size_t pieces; std::vector<uint8_t> order; } kCases[] = {{4, {0, 3, 2, 1}}, {3, {0, 1, 2}}, {7, {0, 3, 2, 1, 4, 5, 6}}, {8, {0, 5, 3, 7, 4, 1, 6, 2}}};
    for (const auto& c : kCases) {
        Bytes program, stored;
        for (size_t i = 0; i < c.pieces; ++i) program.insert(program.end(), 32, uint8_t(i));
        for (const uint8_t piece : c.order) stored.insert(stored.end(), 32, piece);
        CHECK(scramble(program) == stored);
        CHECK(dreamcast::unscramble(stored) == program);
    }
}

TEST_CASE(every_kind_of_size) {
    for (const size_t size : {size_t(0), size_t(1), size_t(31), size_t(32), size_t(33), size_t(2047), size_t(2048), size_t(65536), size_t(100001), size_t((2 << 20) + 5), size_t((5 << 20) + 12345)}) {
        const Bytes program = noise(size, uint32_t(size) + 3);
        CHECK(dreamcast::unscramble(scramble(program)) == program);
    }
}

TEST_CASE(against_a_model) {
    Bytes program(100000);
    for (size_t i = 0; i < program.size(); ++i) program[i] = uint8_t(uint64_t(i) * i * 7 >> 5);
    const Bytes stored = scramble(program);
    CHECK(nue::legacy::sh::code_hash(program.data(), 100000) == 0xF9FBF6CAC1CCB595ull);
    CHECK(nue::legacy::sh::code_hash(stored.data(), 100000) == 0x175647E45620FC35ull);
    CHECK(dreamcast::unscramble(stored) == program);
}

// Functions of 256 bytes, each with a `mov.l @(disp, pc), r1` for an address of main memory that stands 128 bytes further on or more.
static Bytes code() {
    Bytes b;
    for (uint32_t i = 0; i < 400; ++i) {
        const size_t begin = b.size(), literal = 128 + 4 * (i % 32);
        for (int k = 0; k < 128; ++k) little(b, 0x0009, 2);
        b[begin] = uint8_t(literal / 4 - 1);
        b[begin + 1] = 0xD1;
        set_little(b.data() + begin + literal, 0x8C010000u + i * 256);
    }
    return b;
}

TEST_CASE(when_it_is_undone) {
    const Bytes program = code(), mixed = scramble(program);
    CHECK(program != mixed);
    BootFile f;
    dreamcast::finish_boot_file(program, false, BootOrder::by_disc, &f);                    // from a GD-ROM
    CHECK(f.bytes == program && !f.was_scrambled);
    const uint64_t hash = f.hash;
    CHECK(hash == nue::legacy::sh::code_hash(program.data(), uint32_t(program.size())));
    dreamcast::finish_boot_file(mixed, true, BootOrder::by_disc, &f);                       // from a CD: the same program, so the same hash
    CHECK(f.bytes == program && f.was_scrambled && f.hash == hash);
    dreamcast::finish_boot_file(program, true, BootOrder::by_disc, &f);                     // from a CD that nobody could start
    CHECK(f.bytes == program && !f.was_scrambled && f.hash == hash);
    dreamcast::finish_boot_file(program, true, BootOrder::scrambled, &f);                   // as said, whatever it looks like
    CHECK(f.bytes == dreamcast::unscramble(program) && f.was_scrambled);
    dreamcast::finish_boot_file(mixed, true, BootOrder::whole, &f);
    CHECK(f.bytes == mixed && !f.was_scrambled);
    dreamcast::finish_boot_file(mixed, false, BootOrder::scrambled, &f);
    CHECK(f.bytes == program && f.was_scrambled);
    // Nothing to tell by: as the console does.
    const Bytes any = noise(20000, 77);
    dreamcast::finish_boot_file(any, true, BootOrder::by_disc, &f);
    CHECK(f.bytes == dreamcast::unscramble(any) && f.was_scrambled);
}

TEST_MAIN_BEGIN
    RUN(orders_worked_out_by_hand);
    RUN(every_kind_of_size);
    RUN(against_a_model);
    RUN(when_it_is_undone);
TEST_MAIN_END
