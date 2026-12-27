// Compressed disc images in MAME's format (.chd, version 5 and the older ones that libchdr reads), as a disc of the module `disc`: PlayStation, PlayStation 2, PSP, Saturn; and the tracks of a GD-ROM as the
// image describes them, for the Dreamcast. A module of its own, because it brings three decompressors.
#pragma once

#include "nue_legacy/disc/disc.hpp"

namespace nue::legacy::chd {

enum class Subcode : uint8_t { none, packed, raw };                // of a track: none; R to W, corrected and put in order; the 96 bytes as they come from the disc, one bit of each channel P to W in a byte

struct TrackInfo {
    uint8_t number = 1;
    bool audio = false;
    uint32_t sector_bytes = 2352;                                  // that the image keeps of a sector: 2048, 2324, 2336 or 2352
    uint32_t frames = 0, pregap = 0, postgap = 0;                  // sectors. `frames` are those in the image: the pregap is among them, the first ones, when pregap_in_image; so is `pad`, the last ones
    bool pregap_in_image = false;                                  // otherwise the disc has `pregap` sectors before the track that the image leaves out, as it always does with the postgap
    uint32_t image_frame = 0;                                      // the first one, counted in frames of the image (each track begins at a multiple of 4)
    bool gd_rom = false;                                           // from a CHGD record
    uint32_t pad = 0;                                              // GD-ROM: frames that the area's gap takes
    uint8_t mode = 1;                                              // of the sectors: 1 or 2, 0 for audio. The single track of a DVD, which has no modes, says 2, as disc does with the data of an .iso
    uint8_t session = 1;
    Subcode subcode = Subcode::none;
};

struct OpenOptions {
    uint32_t cached_hunks = 8;                                     // how many hunks stay uncompressed in memory: 8 sectors of a CD each, 2 of a DVD
};

class Image {
public:
    static std::unique_ptr<Image> open(const std::string& path, std::string* error);
    static std::unique_ptr<Image> open(const std::string& path, std::string* error, const OpenOptions& options);
    virtual ~Image() = default;
    virtual const std::vector<TrackInfo>& tracks() const = 0;
    // One frame of the image: 2352 bytes of the sector (audio as little-endian samples, although the file keeps them the other way round). False beyond the end or when the data are damaged.
    // Of a track with fewer than 2352 bytes a sector, those that the image keeps, then zeros: complete_sector() makes the whole of them.
    virtual bool read_frame(uint32_t image_frame, uint8_t out[2352]) = 0;
    // Its subcode, when the track has any.
    virtual bool read_subcode(uint32_t image_frame, uint8_t out[96]) { (void)image_frame; (void)out; return false; }
    virtual uint32_t frames() const { return 0; }                  // of the whole image
    virtual bool dvd() const { return false; }                     // a DVD or a UMD: one track, 2048 bytes a sector
};

// Makes a whole sector, in its place, out of what read_frame() gave: the synchronization, the address of `sector` (0 is 0:02:00), the subheader, and the codes that find and correct errors. Audio and tracks of
// 2352 bytes a sector stay as they are.
void complete_sector(const TrackInfo& track, uint32_t sector, uint8_t data[2352]);

// The image as an ordinary disc, tracks one after the other from sector 0. Not for a GD-ROM, whose second area lies at fixed addresses: dreamcast/loader does that over Image.
std::unique_ptr<disc::Disc> open_disc(const std::string& path, std::string* error);
std::unique_ptr<disc::Disc> open_disc(const std::string& path, std::string* error, const OpenOptions& options);

}  // namespace nue::legacy::chd
