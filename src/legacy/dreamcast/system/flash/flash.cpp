// The five partitions, what the factory writes into the first one, the console's settings, and an image of all of it.
#include "nue_legacy/dreamcast/system/flash.hpp"

#include "nue/core.h"
#include "nue_legacy/machine/endian.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast::system {

namespace {

constexpr FlashPartition kTable[Flash::kPartitions] = {{0x1A000, 0x2000, false}, {0x18000, 0x2000, false}, {0x1C000, 0x4000, true}, {0x10000, 0x8000, true}, {0x00000, 0x10000, true}};

// The factory's text, twice: five digits (the third is where it was sold, the fourth its language, the fifth the television) and the console's name. And the console's own number.
constexpr uint32_t kText[] = {0x1A000, 0x1A0A0}, kNumber = 0x1A056;
constexpr char kName[] = "Dreamcast  ";
constexpr uint32_t kDigits = 5, kNameBytes = sizeof kName - 1;

// The console's settings: block 5 of its partition. Bytes of the 60.
constexpr uint16_t kSettingsBlock = 5;
constexpr uint32_t kDate = 0, kTimeZone = 4, kLanguage = 5, kMono = 6, kNoStart = 7;

template <class E> E digit(uint8_t c, E last) { return c >= '0' && c <= '0' + unsigned(last) ? E(c - '0') : E(0); }

}  // namespace

const FlashPartition* Flash::partition(unsigned number) { return number < kPartitions ? &kTable[number] : nullptr; }

Flash::Flash(const FlashSettings& settings) : bytes_(kBytes, 0xFF) {
    std::fill_n(bytes_.begin() + kTable[kReserved].offset, kTable[kReserved].bytes, uint8_t(0));
    for (const unsigned p : {kSettings, kGames, kOther}) head(p);
    set_settings(settings);
}

// ---------------------------------------------------------------------------------------------------- in and out
bool Flash::load(std::span<const uint8_t> image) {
    if (image.size() != kBytes) return false;
    for (uint32_t i = 0; i < kDigits; ++i) if (image[kText[0] + i] < '0' || image[kText[0] + i] > '9') return false;
    std::copy(image.begin(), image.end(), bytes_.begin());
    step_ = Step::ready;
    bool repaired = false;
    for (const unsigned p : {kSettings, kGames, kOther}) {
        if (has_head(p)) continue;
        nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "flash memory: partition %u of the image has no head: it is made new, and what was in it is gone", p);
        head(p);
        repaired = true;
    }
    if (repaired) tell();
    return true;
}

bool Flash::save(std::span<uint8_t> image) const {
    if (image.size() < kBytes) return false;
    std::copy(bytes_.begin(), bytes_.end(), image.begin());
    return true;
}

// ---------------------------------------------------------------------------------------------------- settings
FlashSettings Flash::settings() const {
    FlashSettings s;
    const uint8_t* text = bytes_.data() + kText[0];
    s.region = digit(text[2], FlashRegion::europe);
    s.language = digit(text[3], FlashLanguage::italian);
    s.broadcast = digit(text[4], FlashBroadcast::pal_n);
    std::copy_n(bytes_.begin() + kNumber, s.console_id.size(), s.console_id.begin());
    uint8_t data[kBlockData];
    if (!last_block(kSettings, kSettingsBlock, data)) return s;
    s.date = machine::load_le<uint32_t>(data + kDate);
    if (data[kLanguage] <= uint8_t(FlashLanguage::italian)) s.language = FlashLanguage(data[kLanguage]);
    s.mono = data[kMono] == 1;
    s.starts_by_itself = data[kNoStart] != 1;
    return s;
}

void Flash::set_settings(const FlashSettings& s) {
    const std::vector<uint8_t> before(bytes_.begin() + kTable[kFactory].offset, bytes_.begin() + kTable[kFactory].offset + kTable[kFactory].bytes);
    for (const uint32_t at : kText) {
        uint8_t* text = bytes_.data() + at;
        text[0] = text[1] = '0';
        text[2] = uint8_t('0' + unsigned(s.region));
        text[3] = uint8_t(s.region == FlashRegion::japan ? '0' : '1');                          // as consoles were sold: 00000, 00110, 00211
        text[4] = uint8_t('0' + unsigned(s.broadcast));
        std::memcpy(text + kDigits, kName, kNameBytes);
    }
    std::copy(s.console_id.begin(), s.console_id.end(), bytes_.begin() + kNumber);
    const bool factory = !std::equal(before.begin(), before.end(), bytes_.begin() + kTable[kFactory].offset);

    uint8_t old[kBlockData], data[kBlockData];
    const bool there = last_block(kSettings, kSettingsBlock, old);
    if (there) std::memcpy(data, old, sizeof data);
    else {
        std::memset(data, 0xFF, sizeof data);
        data[kTimeZone] = 0;
    }
    machine::store_le(data + kDate, s.date);
    data[kLanguage] = uint8_t(s.language);
    data[kMono] = s.mono;
    data[kNoStart] = !s.starts_by_itself;
    if (there && std::memcmp(data, old, sizeof data) == 0) {
        if (factory) tell();
        return;
    }
    if (add_block(kSettings, kSettingsBlock, data)) return;      // which told of the change
    compact(kSettings);
    if (!add_block(kSettings, kSettingsBlock, data)) nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "flash memory: the partition of the settings is full of other blocks: the settings are not kept");
}

// ---------------------------------------------------------------------------------------------------- as the boot ROM offers it
bool Flash::clear(uint32_t offset, const uint8_t* in, uint32_t count) {
    bool one = false;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t& byte = bytes_[offset + i];
        one |= (byte & ~in[i]) != 0;
        byte &= in[i];
    }
    return one;
}

bool Flash::fetch(uint32_t offset, uint8_t* out, uint32_t count) const {
    if (offset > kBytes || count > kBytes - offset) return false;
    std::copy_n(bytes_.begin() + offset, count, out);
    return true;
}

bool Flash::program(uint32_t offset, const uint8_t* in, uint32_t count) {
    if (offset > kBytes || count > kBytes - offset) return false;
    const FlashPartition& factory = kTable[kFactory];
    if (count && offset < factory.offset + factory.bytes && offset + count > factory.offset) return false;
    if (clear(offset, in, count)) tell();
    return true;
}

bool Flash::erase(uint32_t offset) {
    for (unsigned number = kReserved; number < kPartitions; ++number) {
        const FlashPartition& p = kTable[number];
        if (p.offset != offset) continue;
        const auto begin = bytes_.begin() + p.offset, end = begin + p.bytes;
        const bool blank = std::all_of(begin, end, [](uint8_t b) { return b == 0xFF; });
        std::fill(begin, end, uint8_t(0xFF));
        if (!blank) tell();
        return true;
    }
    return false;
}

}  // namespace nue::legacy::dreamcast::system
