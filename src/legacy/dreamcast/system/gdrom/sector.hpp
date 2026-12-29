// Numbers of a disc, what is in one of its sectors, and what the drive says when something is wrong.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::gdrom {

inline constexpr uint32_t kWhole = 2352, kUser = 2048;             // bytes of a sector: all of them, and what a file has there
inline constexpr uint32_t kSectorsASecond = 75, kSamplesASector = 588;                          // of music
inline constexpr uint32_t kFirst = 150;                            // FAD of the first sector that a disc can have
inline constexpr uint8_t kTypeGdRom = 0x80, kTypeCdRom = 0x10, kTypeXa = 0x20, kTypeAudio = 0x00;        // types of disc

struct Msf { uint8_t minute, second, frame; };
constexpr Msf to_msf(uint32_t fad) { return {uint8_t(fad / 75 / 60), uint8_t(fad / 75 % 60), uint8_t(fad % 75)}; }
constexpr uint32_t to_fad(uint32_t minute, uint32_t second, uint32_t frame) { return (minute * 60 + second) * 75 + frame; }
constexpr uint8_t bcd(uint32_t v) { return uint8_t((v / 10 << 4) + v % 10); }                   // 100 to 159, which only a GD-ROM has, are A0 to F9

struct Sense {
    uint8_t key = 0, code = 0, qualifier = 0;
    constexpr bool good() const { return key == 0; }
    constexpr bool operator==(const Sense&) const = default;
};
namespace sense {
inline constexpr Sense kGood{}, kNoDisc{2, 0x3A, 0}, kUnreadable{3, 0x11, 0}, kUnknownCommand{5, 0x20, 0}, kBeyond{5, 0x21, 0}, kBadField{5, 0x24, 0}, kOtherKind{5, 0x64, 0}, kChanged{6, 0x28, 0}, kStopped{0xB, 0, 0};
}

// Which bytes of a sector a read gives. `cooked`: the 2048 that a file has there, wherever the kind of sector keeps them.
struct Form {
    uint16_t offset = 0, bytes = kUser;
    bool cooked = true;
};
inline constexpr Form kFile{};

}  // namespace nue::legacy::dreamcast::system::gdrom
