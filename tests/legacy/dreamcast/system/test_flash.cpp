// The flash memory: what a new one says about the console, blocks until a partition is full, an image that goes out and comes back, and the chip's own commands.
// Where things are is KallistiOS' (dc/flashrom.c: partitions, blocks, the block of the settings). The check values are the published ones of CRC-16/GENIBUS and CRC-16/GSM for the text "123456789".
#include "holly_support.hpp"
#include "nue_legacy/dreamcast/system/flash.hpp"
#include "nue_legacy/machine/endian.hpp"

#include "flash/crc16.hpp"

using namespace nue::legacy::dreamcast::system;
using nue::legacy::dreamcast::test::LogOfHolly;
using nue::legacy::machine::load_le;

namespace {

constexpr uint32_t kFactoryAt = 0x1A000, kSettingsAt = 0x1C000, kGamesAt = 0x10000;

std::string text(const Flash& flash, uint32_t at, uint32_t count) { return std::string(reinterpret_cast<const char*>(flash.bytes().data()) + at, count); }

struct Block {
    uint8_t data[Flash::kBlockData];
    explicit Block(uint8_t first = 0) { for (uint32_t i = 0; i < Flash::kBlockData; ++i) data[i] = uint8_t(first + i * 3); }
    bool operator==(const Block& o) const { return std::memcmp(data, o.data, sizeof data) == 0; }
};
Block read(const Flash& flash, unsigned partition, uint16_t number, bool& there) {
    Block b;
    there = flash.last_block(partition, number, b.data);
    return b;
}

// As a program finds a block, with no help of the class: the map at the end says how many there are, and from the last one back the first with the number and the right check value counts.
const uint8_t* find(const Flash& flash, uint32_t offset, uint32_t bytes, uint32_t maps, uint16_t number) {
    const uint8_t* p = flash.bytes().data() + offset;
    const uint8_t* map = p + bytes - maps * 64;
    uint32_t used = 0;
    while (used < maps * 512 && !(map[used / 8] & (0x80 >> used % 8))) ++used;
    for (uint32_t i = used; i > 0; --i) if (load_le<uint16_t>(p + i * 64) == number && load_le<uint16_t>(p + i * 64 + 62) == crc16(p + i * 64, 62, 0xFFFF)) return p + i * 64;
    return nullptr;
}

}  // namespace

TEST_CASE(check_values) {
    const uint8_t digits[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK_EQ(crc16(digits, 9, 0xFFFF), 0xD64Eu);
    CHECK_EQ(crc16(digits, 9, 0), 0xCE3Cu);
}

TEST_CASE(a_new_one_says_what_the_console_is) {
    struct Sold { FlashRegion region; FlashBroadcast broadcast; const char* text; };
    for (const Sold& s : {Sold{FlashRegion::japan, FlashBroadcast::ntsc, "00000Dreamcast  "}, Sold{FlashRegion::america, FlashBroadcast::ntsc, "00110Dreamcast  "}, Sold{FlashRegion::europe, FlashBroadcast::pal, "00211Dreamcast  "}}) {
        FlashSettings settings;
        settings.region = s.region;
        settings.broadcast = s.broadcast;
        settings.console_id = {1, 2, 3, 4, 5, 6, 7, 8};
        const Flash flash(settings);
        const std::string first = text(flash, kFactoryAt, 16), again = text(flash, kFactoryAt + 0xA0, 16);
        CHECK(first == s.text);
        CHECK(first == again);
        CHECK(text(flash, kFactoryAt + 0x56, 8) == std::string("\1\2\3\4\5\6\7\10", 8));
        CHECK(flash.settings() == settings);
    }
}

TEST_CASE(partitions) {
    uint32_t bytes = 0;
    std::vector<uint8_t> owned(Flash::kBytes, 0);
    for (unsigned number = 0; number < Flash::kPartitions; ++number) {
        const FlashPartition* p = Flash::partition(number);
        CHECK(p != nullptr);
        bytes += p->bytes;
        for (uint32_t i = 0; i < p->bytes; ++i) ++owned[p->offset + i];
    }
    CHECK_EQ(bytes, Flash::kBytes);
    CHECK(std::all_of(owned.begin(), owned.end(), [](uint8_t n) { return n == 1; }));
    CHECK(Flash::partition(5) == nullptr);
    CHECK_EQ(Flash::partition(Flash::kFactory)->offset, 0x1A000u);
    CHECK_EQ(Flash::partition(Flash::kSettings)->offset, 0x1C000u);
    CHECK_EQ(Flash::partition(Flash::kGames)->bytes, 0x8000u);
    const Flash flash;
    for (const unsigned number : {Flash::kSettings, Flash::kGames, Flash::kOther}) {
        CHECK(text(flash, Flash::partition(number)->offset, 16) == "KATANA_FLASH____");
        CHECK_EQ(flash.bytes()[Flash::partition(number)->offset + 16], number);
        CHECK_EQ(flash.bytes()[Flash::partition(number)->offset + 17], 0u);
    }
}

TEST_CASE(settings_where_programs_look_for_them) {
    FlashSettings s;
    s.language = FlashLanguage::spanish;
    s.mono = true;
    s.starts_by_itself = false;
    s.date = 0x5BFC8900;                                           // about when the first console was sold
    Flash flash(s);
    const uint8_t* block = find(flash, kSettingsAt, 0x4000, 1, 5);
    CHECK(block != nullptr);
    if (!block) return;
    CHECK_EQ(load_le<uint32_t>(block + 2), 0x5BFC8900u);
    CHECK_EQ(block[7], 4u);
    CHECK_EQ(block[8], 1u);
    CHECK_EQ(block[9], 1u);
    CHECK(flash.settings() == s);

    // Other settings are another block; the same ones are none.
    const uint32_t room = flash.free_blocks(Flash::kSettings);
    unsigned told = 0;
    flash.on_change([&] { ++told; });
    flash.set_settings(s);
    CHECK_EQ(told, 0u);
    CHECK_EQ(flash.free_blocks(Flash::kSettings), room);
    s.language = FlashLanguage::german;
    s.mono = false;
    flash.set_settings(s);
    CHECK_EQ(told, 1u);
    CHECK_EQ(flash.free_blocks(Flash::kSettings), room - 1);
    CHECK(flash.settings() == s);

    // What a program wrote into the block besides the settings stays there.
    Block b;
    CHECK(flash.last_block(Flash::kSettings, 5, b.data));
    b.data[20] = 0x42;
    CHECK(flash.add_block(Flash::kSettings, 5, b.data));
    s.language = FlashLanguage::french;
    flash.set_settings(s);
    CHECK(flash.last_block(Flash::kSettings, 5, b.data));
    CHECK_EQ(b.data[20], 0x42u);
    CHECK_EQ(b.data[5], 3u);

    // A partition full of settings makes room by itself.
    for (uint32_t i = 0; i < 300; ++i) {
        s.date = i;
        flash.set_settings(s);
    }
    CHECK(flash.settings() == s);
}

TEST_CASE(blocks_until_it_is_full) {
    Flash flash;
    CHECK_EQ(flash.free_blocks(Flash::kGames), 0x8000u / 64 - 2);                                 // the head, and one block of map
    CHECK_EQ(flash.free_blocks(Flash::kOther), 0x10000u / 64 - 3);                                // 64 KiB have two
    CHECK_EQ(flash.free_blocks(Flash::kSettings), 0x4000u / 64 - 2 - 1);                          // the settings of a new one
    CHECK_EQ(flash.free_blocks(Flash::kFactory), 0u);

    bool there = true;
    read(flash, Flash::kGames, 7, there);
    CHECK(!there);
    unsigned told = 0;
    flash.on_change([&] { ++told; });
    const uint32_t room = flash.free_blocks(Flash::kGames);
    for (uint32_t i = 0; i < room; ++i) CHECK(flash.add_block(Flash::kGames, uint16_t(i % 5), Block(uint8_t(i)).data));
    CHECK_EQ(told, room);
    CHECK_EQ(flash.free_blocks(Flash::kGames), 0u);
    CHECK(!flash.add_block(Flash::kGames, 1, Block(1).data));
    CHECK_EQ(told, room);
    for (uint32_t number = 0; number < 5; ++number) {              // the last one of each number
        uint32_t last = room - 1;
        while (last % 5 != number) --last;
        CHECK(read(flash, Flash::kGames, uint16_t(number), there) == Block(uint8_t(last)));
        CHECK(there);
        const uint8_t* same = find(flash, kGamesAt, 0x8000, 1, uint16_t(number));
        CHECK(same && std::memcmp(same + 2, Block(uint8_t(last)).data, Flash::kBlockData) == 0);
    }
    CHECK(flash.compact(Flash::kGames));
    CHECK_EQ(flash.free_blocks(Flash::kGames), room - 5);
    CHECK(read(flash, Flash::kGames, 0, there) == Block(uint8_t((room - 1) / 5 * 5)));
    CHECK(there);

    CHECK(!flash.add_block(Flash::kFactory, 1, Block().data));
    CHECK(!flash.last_block(Flash::kReserved, 1, Block().data));
    CHECK(!flash.compact(9));
}

TEST_CASE(a_damaged_block_does_not_count) {
    Flash flash;
    CHECK(flash.add_block(Flash::kGames, 3, Block(1).data));
    CHECK(flash.add_block(Flash::kGames, 3, Block(2).data));
    const uint8_t zero = 0;
    CHECK(flash.program(kGamesAt + 2 * 64 + 20, &zero, 1));        // into the second one
    bool there = false;
    CHECK(read(flash, Flash::kGames, 3, there) == Block(1));
    CHECK(there);

    // The place where the next one goes has been written to: it goes one further.
    CHECK(flash.program(kGamesAt + 3 * 64 + 10, &zero, 1));
    const uint32_t room = flash.free_blocks(Flash::kGames);
    CHECK(flash.add_block(Flash::kGames, 4, Block(9).data));
    CHECK_EQ(flash.free_blocks(Flash::kGames), room - 2);
    CHECK(read(flash, Flash::kGames, 4, there) == Block(9));
    CHECK(there);
}

TEST_CASE(writing_only_clears_and_erasing_sets) {
    Flash flash;
    unsigned told = 0;
    flash.on_change([&] { ++told; });
    const uint32_t at = kGamesAt + 0x1000;
    const uint8_t first[] = {0xF0, 0xFF}, second[] = {0x3C, 0xFF};
    uint8_t now[2];
    CHECK(flash.program(at, first, 2));
    CHECK(flash.program(at, second, 2));
    CHECK(flash.fetch(at, now, 2));
    CHECK_EQ(now[0], 0x30u);
    CHECK_EQ(now[1], 0xFFu);
    CHECK_EQ(told, 2u);
    CHECK(flash.program(at, second, 2));                           // nothing left to clear
    CHECK_EQ(told, 2u);

    CHECK(!flash.erase(at));                                       // only where a partition begins
    CHECK(!flash.erase(kFactoryAt));
    CHECK(flash.erase(kGamesAt));
    CHECK_EQ(told, 3u);
    CHECK(std::all_of(flash.bytes().begin() + kGamesAt, flash.bytes().begin() + kGamesAt + 0x8000, [](uint8_t b) { return b == 0xFF; }));
    CHECK(text(flash, 0, 6) == "KATANA");                          // the neighbours are as they were
    CHECK(!flash.add_block(Flash::kGames, 1, Block().data));     // without a head it takes no blocks
    CHECK(flash.compact(Flash::kGames));
    CHECK(flash.add_block(Flash::kGames, 1, Block().data));

    CHECK(!flash.program(kFactoryAt, first, 2));                   // protected
    CHECK(!flash.program(kFactoryAt - 1, first, 2));
    CHECK(text(flash, kFactoryAt, 5) == "00110");
    CHECK(!flash.fetch(Flash::kBytes - 1, now, 2));
    CHECK(!flash.fetch(0xFFFFFFFF, now, 2));
    CHECK(!flash.program(Flash::kBytes, first, 1));
    CHECK(flash.fetch(Flash::kBytes - 2, now, 2));
}

TEST_CASE(an_image_goes_out_and_comes_back) {
    FlashSettings s;
    s.region = FlashRegion::europe;
    s.broadcast = FlashBroadcast::pal;
    s.language = FlashLanguage::italian;
    Flash one(s);
    CHECK(one.add_block(Flash::kGames, 77, Block(5).data));
    std::vector<uint8_t> image(Flash::kBytes);
    CHECK(one.save(image));
    CHECK(!one.save(std::span<uint8_t>(image).first(100)));

    Flash other;
    unsigned told = 0;
    other.on_change([&] { ++told; });
    CHECK(other.load(image));
    CHECK_EQ(told, 0u);
    CHECK(other.settings() == s);
    bool there = false;
    CHECK(read(other, Flash::kGames, 77, there) == Block(5));
    CHECK(there);

    CHECK(!other.load(std::span<const uint8_t>(image).first(0x10000)));
    std::vector<uint8_t> wrong(Flash::kBytes, 0);
    CHECK(!other.load(wrong));
    CHECK(other.settings() == s);                                  // as it was

    LogOfHolly log;
    image[kGamesAt] = 0;                                           // the head of one partition
    CHECK(other.load(image));
    CHECK_EQ(log.with("partition 3"), 1u);
    CHECK_EQ(told, 1u);
    CHECK(other.settings() == s);
    read(other, Flash::kGames, 77, there);
    CHECK(!there);
    CHECK(other.add_block(Flash::kGames, 77, Block(6).data));
}

// ---------------------------------------------------------------------------------------------------- the chip
TEST_CASE(the_chip) {
    Flash flash;
    unsigned told = 0;
    flash.on_change([&] { ++told; });
    constexpr uint32_t kBase = 0x00200000;
    const auto out = [&](uint32_t at, uint8_t v) { flash.write(kBase + at, v, 1); };
    const auto in = [&](uint32_t at, unsigned bytes = 1) { return uint32_t(flash.read(kBase + at, bytes)); };
    const auto open = [&](uint8_t command) { out(0x5555, 0xAA); out(0x2AAA, 0x55); out(0x5555, command); };

    CHECK_EQ(in(kFactoryAt, 4), 0x31313030u);                      // "0011"
    CHECK_EQ(in(kFactoryAt + 2, 2), 0x3131u);
    open(0xA0);
    out(0x100C0, 0x5A);
    CHECK_EQ(in(0x100C0), 0x5Au);
    CHECK_EQ(told, 1u);
    open(0xA0);
    out(0x100C0, 0xF0);                                            // a byte, and no command
    CHECK_EQ(in(0x100C0), 0x50u);

    open(0x90);                                                    // who are you
    CHECK_EQ(in(0), 0x04u);
    CHECK_EQ(in(1), 0x40u);
    CHECK_EQ(in(kFactoryAt + 2), 1u);
    CHECK_EQ(in(kGamesAt + 2), 0u);
    out(0, 0xF0);
    CHECK_EQ(in(0), uint32_t('K'));

    open(0x80);
    out(0x5555, 0xAA);
    out(0x2AAA, 0x55);
    out(kGamesAt + 0x1234, 0x30);                                  // anywhere in it
    CHECK_EQ(in(0x100C0), 0xFFu);
    CHECK_EQ(in(kGamesAt), 0xFFu);
    CHECK_EQ(in(kSettingsAt), uint32_t('K'));

    LogOfHolly log;
    open(0xA0);
    out(kFactoryAt, 0);                                            // protected
    CHECK_EQ(in(kFactoryAt), uint32_t('0'));
    CHECK_EQ(log.with("flash memory"), 1u);
    out(0x5555, 0xAA);
    out(0x5555, 0x55);                                             // the wrong door: nothing opens
    out(0x5555, 0xA0);
    out(kSettingsAt, 0);
    CHECK_EQ(in(kSettingsAt), uint32_t('K'));

    open(0x80);
    open(0x10);                                                    // all of it, but the factory's
    CHECK_EQ(in(kSettingsAt), 0xFFu);
    CHECK_EQ(in(0), 0xFFu);
    CHECK_EQ(in(kFactoryAt), uint32_t('0'));
}

TEST_MAIN_BEGIN
    RUN(check_values);
    RUN(a_new_one_says_what_the_console_is);
    RUN(partitions);
    RUN(settings_where_programs_look_for_them);
    RUN(blocks_until_it_is_full);
    RUN(a_damaged_block_does_not_count);
    RUN(writing_only_clears_and_erasing_sets);
    RUN(an_image_goes_out_and_comes_back);
    RUN(the_chip);
TEST_MAIN_END
