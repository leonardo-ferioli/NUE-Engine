// Compressed disc images in MAME's format (.chd, version 5 and the older ones that libchdr reads), as a disc of the module `disc`: PlayStation, PlayStation 2, PSP, Saturn; and the tracks of a GD-ROM as the
// image describes them, for the Dreamcast. A module of its own, because it brings three decompressors.
#pragma once

#include "nue_legacy/disc/disc.hpp"

namespace nue::legacy::chd {

struct TrackInfo {
    uint8_t number = 1;
    bool audio = false;
    uint32_t sector_bytes = 2352;                                  // that the image keeps of a sector: 2048, 2336 or 2352
    uint32_t frames = 0, pregap = 0, postgap = 0;                  // sectors
    bool pregap_in_image = false;
    uint32_t image_frame = 0;                                      // the first one, counted in frames of the image (each track begins at a multiple of 4)
    bool gd_rom = false;                                           // from a CHGD record
    uint32_t pad = 0;                                              // GD-ROM: frames that the area's gap takes
};

class Image {
public:
    static std::unique_ptr<Image> open(const std::string& path, std::string* error);
    virtual ~Image() = default;
    virtual const std::vector<TrackInfo>& tracks() const = 0;
    // One frame of the image: 2352 bytes of the sector (audio as little-endian samples, although the file keeps them the other way round). False beyond the end or when the data are damaged.
    virtual bool read_frame(uint32_t image_frame, uint8_t out[2352]) = 0;
};

// The image as an ordinary disc, tracks one after the other from sector 0. Not for a GD-ROM, whose second area lies at fixed addresses: dreamcast/loader does that over Image.
std::unique_ptr<disc::Disc> open_disc(const std::string& path, std::string* error);

}  // namespace nue::legacy::chd
