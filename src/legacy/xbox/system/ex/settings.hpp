// The settings memory: 256 bytes on a chip of the console, which its owner fills in the dashboard and a title reads by the number of a setting. The bytes are made from
// SystemConfig; a title that asks for a whole block (0xFF, 0xFFFF) gets them as the chip has them, with their checksums.
//
//   0 to 47     the part that a console encrypts: hard disk key, region of the titles it plays. NUE has no key: the bytes are plain, and zeros in front of them say so, as
//               on a development kit
//   48 to 95    from the factory: serial number, network address, region of the picture
//   96 to 191   the owner's
#pragma once
#include "kernel.hpp"

#include <array>

namespace nue::legacy::xbox::system::ex {

enum SettingIndex : uint32_t {
    kTimeZoneBias = 0, kStandardName, kStandardDate, kStandardBias, kDaylightName, kDaylightDate, kDaylightBias, kLanguage, kVideo, kAudio, kParentalGames, kParentalPassword, kParentalMovies,
    kAddress, kNameServer, kGateway, kSubnet, kMiscellaneous, kDvdRegion,
    kUserBlock = 0xFF, kSerialNumber = 0x100, kEthernetAddress, kOnlineKey, kAvRegion, kGameRegion, kLastFactory = 0x1FF, kEncryptedBlock = 0xFFFE, kEverything = 0xFFFF,
};
enum SettingType : uint32_t { kTypeBytes = 3, kTypeNumber = 4 };                            // REG_BINARY, REG_DWORD

struct Setting { uint32_t index; uint16_t offset, bytes; SettingType type; };
// XBOX_REFURB_INFO: how often the console was switched on and since when, for the workshop that repairs it. It lies in a sector of the hard disk in front of its partitions.
struct RefurbInfo { uint32_t Signature, PowerCycles; int64_t FirstSwitchedOn; };
inline constexpr uint32_t kRefurbSignature = 0x52465242;

const Setting* find_setting(uint32_t index);                                                // null: there is none
std::span<const Setting> single_settings();                                                 // without the three blocks

class Settings {
public:
    static Settings& of(Kernel& k);                                                         // made from the configuration and the file at the first use
    std::span<const uint8_t> bytes() const { return bytes_; }
    uint32_t number(uint32_t index) const;                                                  // of a setting that is one
    void write(Kernel& k, uint32_t offset, std::span<const uint8_t> bytes);                 // puts the checksums right and keeps it for the next run

    RefurbInfo& refurb_info(Kernel& k);                                                     // kept in the same file. The first call of a run counts it
    void keep(Kernel& k) const;                                                             // writes the file

private:
    void configure(const SystemConfig& config);
    void load(Kernel& k);
    void seal();
    std::array<uint8_t, 256> bytes_{}, configured_{};
    RefurbInfo refurb_{};
    bool ready_ = false, counted_ = false;
};

}  // namespace nue::legacy::xbox::system::ex
