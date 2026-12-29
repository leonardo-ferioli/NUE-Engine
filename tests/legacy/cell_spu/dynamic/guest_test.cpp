// Code that comes and goes while the program runs: a second program by DMA, a third one over it, an instruction that the program changes itself.
#include "dynamic/places.hpp"
#include "first/both_ways.hpp"
#include "main.h"
#include "second.h"

#include <map>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
std::string folder;

// The part of an MFC that the program needs: a transfer is done as soon as it is asked for.
class Transfers {
public:
    explicit Transfers(Side& side) : side_(side) {
        for (const auto& [address, file] : {std::pair(kSecond, "second.elf"), std::pair(kThird, "third.elf")}) {
            const auto whole = std::make_unique<Side>(false, read_file(folder + file));
            memory_[address].assign(whole->ls + kPlace, whole->ls + kPlace + kBytes);
        }
        side.console.take = [this](SPUContext& ctx, uint32_t channel, uint32_t value) { write(ctx, channel, value); };
        side.console.answer = [this](SPUContext&, uint32_t channel) { return channel == RdTagStat ? done_ & mask_ : 0; };
    }
    uint32_t count = 0;

private:
    void write(SPUContext& ctx, uint32_t channel, uint32_t value) {
        switch (channel) {
            case MfcLsa: lsa_ = value; break;
            case MfcEal: address_ = value; break;
            case MfcSize: size_ = value; break;
            case MfcTagId: tag_ = value; break;
            case WrTagMask: mask_ = value; break;
            case MfcCmd: {
                const auto from = memory_.find(address_);
                CHECK(value == 0x40 && from != memory_.end() && size_ == kBytes);
                if (from == memory_.end()) break;
                std::memcpy(side_.ls + lsa_, from->second.data(), size_);
                code_written(ctx, lsa_, size_);
                done_ |= 1u << tag_;
                ++count;
                break;
            }
            default: break;
        }
    }
    Side& side_;
    std::map<uint32_t, std::vector<uint8_t>> memory_;
    uint32_t lsa_ = 0, address_ = 0, size_ = 0, tag_ = 0, mask_ = 0, done_ = 0;
};

void both_ways(uint32_t flags, uint32_t transfers, uint32_t ten, uint32_t twelve) {
    const std::vector<uint8_t> file = read_file(folder + "main.elf");
    auto a = std::make_unique<Side>(true, file), b = std::make_unique<Side>(false, file);
    for (Side* side : {a.get(), b.get()}) {
        Transfers mfc(*side);
        spu_preferred(side->ctx.r[3], flags);
        CHECK_EQ(uint32_t(side->go()), uint32_t(kStopped));
        CHECK_EQ(mfc.count, transfers);
        CHECK(side->console.written(WrOutMbox) == (std::vector<uint32_t>{ten, twelve}));
        side->console.take = nullptr, side->console.answer = nullptr;
    }
    CHECK(same(*a, *b, "dynamic"));
}

TEST_CASE(a_second_program) {
    both_ways(0, 1, 32, 2);
    CHECK_EQ(missed_sum(), 0ull);
    say_missed();
}
TEST_CASE(a_third_one_in_between) {
    both_ways(1, 3, (32 + 3) * 32, 2);
    CHECK_EQ(missed_sum(), 2ull);                       // the two instructions of the third one, which has no translation. The second one is recognised when it is there again
    say_missed();
}
TEST_CASE(an_instruction_changes) {
    const uint64_t before = missed_sum();
    both_ways(2, 1, 32, (((0 + 1) * 2 + 100) * 2 + 1) * 2);
    const uint64_t interpreted = missed_sum() - before;
    CHECK(interpreted > 0);                             // while the changed instruction was there, the image was not what lay in the local store
    CHECK(interpreted < 30);                            // and as soon as the old one was back, it was
    say_missed();
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    folder = std::string(argv[1]) + "/";
    add_image(main_image);
    add_image(second_image);
    RUN(a_second_program);
    RUN(a_third_one_in_between);
    RUN(an_instruction_changes);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
