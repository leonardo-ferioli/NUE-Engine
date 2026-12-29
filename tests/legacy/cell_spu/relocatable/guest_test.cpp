// One translation of a program that can lie anywhere, at three places: each as it would be alone, and one after the other in the same local store.
#include "first/both_ways.hpp"
#include "guest.h"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
constexpr uint32_t kPlaces[] = {0x4000, 0x12340, 0x2A0C0};
std::vector<uint8_t> program;

void to_the_end(Side& side) { while (side.go() == kStopped && side.console.asked.back().number != 0x100) {} }

TEST_CASE(anywhere) {
    const uint32_t expected = ((((1u * 8 + 2) * 8 + 3 + 1000) * 2 + 5) * 2 + 7) * 2;
    std::unique_ptr<Side> all[2] = {std::make_unique<Side>(true, std::vector<uint8_t>()), std::make_unique<Side>(false, std::vector<uint8_t>())};
    for (const auto& side : all) side->console.answer = [](SPUContext&, uint32_t) { return 7u; };
    for (const uint32_t place : kPlaces) {
        for (const auto& side : all) {
            std::memcpy(side->ls + place, program.data(), program.size());
            code_written(side->ctx, place, uint32_t(program.size()));
            side->ctx.pc = place;
            to_the_end(*side);
            CHECK_EQ(side->word(10), expected);
            CHECK_EQ(side->word(2), place + 12);
            CHECK_EQ(side->console.written(WrOutMbox).back(), place + 12);
        }
        CHECK(same(*all[0], *all[1], "somewhere"));
        uint32_t base = 0;
        CHECK(find_image(all[0]->ls, place, &base) == &guest_image);
        CHECK_EQ(base, place);
    }
    CHECK_EQ(missed_sum(), 0ull);
    say_missed();
}

TEST_CASE(what_it_says_of_itself) {
    CHECK(guest_image.relocatable);
    CHECK_EQ(guest_image.address, 0u);
    CHECK(guest_image.bytes == nullptr);                // the configuration wants only the hash
    CHECK(guest_image.start != 0);
    CHECK_EQ(guest_image.start, code_hash({program.data(), 16}));
    CHECK_EQ(guest_image.hash, code_hash({program.data(), guest_image.size}));
    CHECK(guest_image.size < program.size());           // the numbers behind the code are not part of it
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    program = read_file(std::string(argv[1]) + "/guest.bin");
    add_image(guest_image);
    RUN(what_it_says_of_itself);
    RUN(anywhere);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
