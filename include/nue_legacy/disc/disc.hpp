// A disc of a console as its loader and its drive see it: sectors by number, tracks, and an ISO 9660 file system on top (iso9660.hpp). The formats people keep their discs in: .iso (2048 bytes a sector), .bin with
// .cue (2352, several tracks), .cso (compressed), and a folder with the files of a disc. No keys and no protection: what a disc is encrypted with is not this module's business.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::disc {

enum class TrackKind : uint8_t { mode1, mode2, audio };
struct Track { uint8_t number = 1; TrackKind kind = TrackKind::mode2; uint32_t first = 0, sectors = 0; };       // `first`: logical sector; second 0:02:00 of the disc is sector 0

inline constexpr uint32_t kDataBytes = 2048, kRawBytes = 2352, kSectorsPerSecond = 75, kLeadIn = 150;

class Disc {
public:
    virtual ~Disc() = default;
    virtual uint32_t sectors() const = 0;
    virtual const std::vector<Track>& tracks() const = 0;
    // The 2048 bytes of data of a sector. False beyond the end and for audio.
    virtual bool read_data(uint32_t sector, uint8_t out[kDataBytes]) = 0;
    // The whole sector: sync, header, subheader, data (audio: 588 stereo samples). When the image has only the data the rest is made, as a mode 2 form 1 sector without error codes.
    virtual bool read_raw(uint32_t sector, uint8_t out[kRawBytes]) = 0;
    // Subchannel Q as the drive reports it (12 bytes, with a right or a deliberately wrong checksum): from a .sub or .sbi beside the image, made from the tracks otherwise.
    virtual void read_q(uint32_t sector, uint8_t out[12]) = 0;
};

// By the extension of `path` (native path): .iso .bin .img .cue .cso, or a folder. Null with a message.
std::unique_ptr<Disc> open(const std::string& path, std::string* error);
// An image in memory: `sector_bytes` 2048 or 2352. Tests make discs this way.
std::unique_ptr<Disc> from_memory(std::vector<uint8_t> image, uint32_t sector_bytes);

struct Position { uint8_t minute, second, frame; };        // binary, not BCD; the lead-in included
inline Position position_of(uint32_t sector) { const uint32_t f = sector + kLeadIn; return {uint8_t(f / 75 / 60), uint8_t(f / 75 % 60), uint8_t(f % 75)}; }
inline uint32_t sector_of(Position p) { return (uint32_t(p.minute) * 60 + p.second) * 75 + p.frame - kLeadIn; }
inline uint8_t to_bcd(uint8_t v) { return uint8_t(v / 10 << 4 | v % 10); }
inline uint8_t from_bcd(uint8_t v) { return uint8_t((v >> 4) * 10 + (v & 15)); }

}  // namespace nue::legacy::disc
