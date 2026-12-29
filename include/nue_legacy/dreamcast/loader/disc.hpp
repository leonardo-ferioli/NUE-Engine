// Discs of the Dreamcast out of the files that people keep them in, as the drive reads them (dreamcast::GdDisc): tracks at their frame addresses (FAD: the logical block + 150), sectors as data or whole.
//
//   std::string error;
//   std::unique_ptr<GdDisc> disc = open_disc("game.gdi", &error);
//
// GDI, CUE with BIN, CDI, ISO and single tracks, and a program without a disc. Compressed images (.chd): chd.hpp. A wrong image is a message, never a crash; a sector that cannot be read is false and one line in the log.
#pragma once

#include "nue_legacy/disc/disc.hpp"
#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::dreamcast {

inline constexpr uint32_t kHighDensityFad = 45150;                 // where the high density area of a GD-ROM begins: logical block 45000
inline constexpr uint32_t kGdLeadOutFad = 549300;                  // and where it ends, on every disc
inline constexpr uint32_t kBootSectors = 16;                       // of the boot area: the description, and Sega's start-up code

// By what the file holds, and by its extension for the ones that are text (native path; UTF-8 is taken too). Null with a message.
std::unique_ptr<GdDisc> open_disc(const std::string& path, std::string* error = nullptr);

// A program without a disc (homebrew, a test): a GD-ROM with a description, a file system and this one file, called 1ST_READ.BIN. Its boot area has no start-up code.
std::unique_ptr<GdDisc> disc_from_program(std::vector<uint8_t> program, const std::string& title = "PROGRAM");

// ---------------------------------------------------------------------------------------------------- discs made of tracks: what every reader of a format ends in, and what tests use
// The sectors that an image keeps of one track. One thread at a time.
class TrackData {
public:
    virtual ~TrackData() = default;
    // Sector `index`: the first TrackImage::sector_bytes of `out`. False when the image is damaged there.
    virtual bool read(uint32_t index, uint8_t out[2448]) = 0;
};
std::shared_ptr<TrackData> track_data(std::vector<uint8_t> bytes, uint32_t sector_bytes);

struct TrackImage {
    std::shared_ptr<TrackData> data;
    uint32_t sectors = 0;                                          // in `data`
    uint32_t sector_bytes = 2048;                                  // 2048, 2324 (form 2), 2336 (mode 2 with its subheader), 2352, or 2448: the whole sector and its subcode, which is not used
    bool audio = false, high_byte_first = false;                   // the second: of the samples
    uint8_t mode = 1;                                              // of data, 1 or 2. A whole sector says it itself
    uint8_t number = 0;                                            // 0: one more than the track before
    // Of a GD-ROM: 1 the low density area, 2 the high density one. 0: the image does not say; then the addresses that whole sectors have in their header tell where another session begins, and without them a last
    // track with data is taken for one, as on the CDs that this console boots.
    uint8_t session = 0;
    uint32_t before = 0;                                           // how many of the sectors in `data`, the first ones, are the pause before the track
    // FAD where the track begins, behind the pause. 0: the image does not say, and the track follows the one before it, at a session's distance when it begins one.
    uint32_t first = 0;
    // With first 0: sectors that the disc has between the track before and these, and the image has not. Where a session begins, a number too small to be the distance between two is taken for the pause alone, and the
    // usual distance is added.
    uint32_t gap = 0;
    uint32_t after = 0;                                            // the same behind the track: they are read as zeros
};
// A track runs on to where the next one of its session begins: what the image does not have there is read as zeros. Null with a message when the tracks cannot be a disc.
std::unique_ptr<GdDisc> disc_from_tracks(std::vector<TrackImage> tracks, bool gd_rom, std::string* error = nullptr);

// ---------------------------------------------------------------------------------------------------- files
// The disc as the module `disc` sees one, so that a disc::FileSystem can be mounted on it: sectors are logical blocks (FAD - 150), and the first 16 behind the boot area, where the volume descriptors are, are found at
// 16 to 31 too. `disc` must outlive it.
//
//   disc::FileSystem files;
//   const auto view = boot_view(*disc);
//   if (files.mount(*view, &error)) files.read_all("1ST_READ.BIN", &bytes);
std::unique_ptr<disc::Disc> boot_view(GdDisc& disc);

}  // namespace nue::legacy::dreamcast
