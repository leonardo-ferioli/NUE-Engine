#include "ex/settings.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::ex {
namespace {
constexpr uint32_t kEncrypted = 0, kFactory = 48, kUser = 96, kUserBytes = 96, kEnd = 256;
constexpr uint32_t kHardDiskKey = 28;                       // in the encrypted part, behind a checksum and 8 random bytes

constexpr Setting kSettings[] = {
    {kTimeZoneBias, kUser + 4, 4, kTypeNumber},      {kStandardName, kUser + 8, 4, kTypeBytes},       {kDaylightName, kUser + 12, 4, kTypeBytes},     {kStandardDate, kUser + 24, 4, kTypeNumber},
    {kDaylightDate, kUser + 28, 4, kTypeNumber},     {kStandardBias, kUser + 40, 4, kTypeNumber},     {kDaylightBias, kUser + 44, 4, kTypeNumber},    {kLanguage, kUser + 48, 4, kTypeNumber},
    {kVideo, kUser + 52, 4, kTypeNumber},            {kAudio, kUser + 56, 4, kTypeNumber},            {kParentalGames, kUser + 60, 4, kTypeNumber},   {kParentalPassword, kUser + 64, 4, kTypeNumber},
    {kParentalMovies, kUser + 68, 4, kTypeNumber},   {kAddress, kUser + 72, 4, kTypeNumber},          {kNameServer, kUser + 76, 4, kTypeNumber},      {kGateway, kUser + 80, 4, kTypeNumber},
    {kSubnet, kUser + 84, 4, kTypeNumber},           {kMiscellaneous, kUser + 88, 4, kTypeNumber},    {kDvdRegion, kUser + 92, 4, kTypeNumber},       {kSerialNumber, kFactory + 4, 12, kTypeBytes},
    {kEthernetAddress, kFactory + 16, 6, kTypeBytes}, {kOnlineKey, kFactory + 24, 16, kTypeBytes},    {kAvRegion, kFactory + 40, 4, kTypeNumber},     {kGameRegion, kEncrypted + 44, 4, kTypeNumber},
    {kUserBlock, kUser, kUserBytes, kTypeBytes},     {kEncryptedBlock, kEncrypted, 48, kTypeBytes},   {kEverything, 0, kEnd, kTypeBytes},
};
constexpr size_t kBlocks = 3;                               // at the end of the table

uint32_t word(std::span<const uint8_t> b, size_t at) { uint32_t v; std::memcpy(&v, &b[at], 4); return v; }
void put(std::span<uint8_t> b, size_t at, uint32_t v) { std::memcpy(&b[at], &v, 4); }

// The words of a block, its checksum in front included, add up to all ones when what does not fit 32 bits is added in again at the bottom.
void seal_block(std::span<uint8_t> block) {
    uint64_t sum = 0;
    for (size_t at = 4; at < block.size(); at += 4) sum += word(block, at);
    while (sum >> 32) sum = (sum & 0xFFFFFFFF) + (sum >> 32);
    put(block, 0, ~uint32_t(sum));
}
}  // namespace

const Setting* find_setting(uint32_t index) {
    for (const Setting& s : kSettings) if (s.index == index) return &s;
    return nullptr;
}
std::span<const Setting> single_settings() { return std::span<const Setting>(kSettings).first(std::size(kSettings) - kBlocks); }

Settings& Settings::of(Kernel& k) {
    Settings& s = k.state<Settings>();
    if (!s.ready_) {
        s.ready_ = true;
        s.configure(k.config);
        s.load(k);
        s.seal();
    }
    return s;
}

void Settings::configure(const SystemConfig& c) {
    const auto number = [&](uint32_t index, uint32_t value) { put(bytes_, find_setting(index)->offset, value); };
    number(kTimeZoneBias, uint32_t(c.time_zone_minutes));
    number(kLanguage, c.language);
    number(kVideo, c.video);
    number(kAudio, c.audio);
    number(kDvdRegion, c.game_region == 1 ? 1 : 2);         // the codes of DVD films: 1 North America, 2 Japan and Europe
    number(kAvRegion, c.av_region);
    number(kGameRegion, c.game_region);
    std::memcpy(&bytes_[find_setting(kSerialNumber)->offset], c.serial.data(), std::min<size_t>(c.serial.size(), 12));
    std::memcpy(&bytes_[find_setting(kEthernetAddress)->offset], c.ethernet_address.data(), 6);
    std::memcpy(&bytes_[kHardDiskKey], c.hard_disk_key.data(), 16);
    configured_ = bytes_;
}
void Settings::seal() {
    seal_block(std::span<uint8_t>(bytes_).subspan(kFactory, kUser - kFactory));
    seal_block(std::span<uint8_t>(bytes_).subspan(kUser, kUserBytes));
}

uint32_t Settings::number(uint32_t index) const { return word(bytes_, find_setting(index)->offset); }

// The console counts at each start, whether a title asks or not; here a run counts when its title asks, so that others leave no file behind. A quick restart into another
// executable is not a new start.
RefurbInfo& Settings::refurb_info(Kernel& k) {
    if (!counted_) {
        counted_ = true;
        if (refurb_.Signature != kRefurbSignature) refurb_ = {kRefurbSignature, 1, int64_t(k.system_time())};
        else if (k.config.launch_data.empty()) ++refurb_.PowerCycles;
        keep(k);
    }
    return refurb_;
}

void Settings::write(Kernel& k, uint32_t offset, std::span<const uint8_t> bytes) {
    std::copy(bytes.begin(), bytes.end(), bytes_.begin() + offset);
    seal();
    keep(k);
}

}  // namespace nue::legacy::xbox::system::ex
