// What a cue sheet says, and with the same words every other form of image: files, the tracks in them, and where each index of a track is. make_disc() puts the disc together.
#pragma once

#include "image/sector.hpp"
#include "image/source.hpp"
#include "image/subchannel.hpp"

#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::disc {

struct SheetFile { std::string name; std::shared_ptr<Source> source; };             // the name is for messages
struct SheetIndex { uint8_t number = 1; uint32_t file = 0, frame = 0; };             // `frame`: sectors from the beginning of that file
struct SheetTrack {
    uint8_t number = 1;
    SectorForm form;
    uint8_t flags = 0;                                             // of the control field in subchannel Q: 1 emphasis, 2 copying permitted, 8 four channels
    uint32_t pregap = 0, postgap = 0;                              // sectors before and behind that no file has
    std::vector<SheetIndex> indexes;                               // 0 is the pause before the track and may be missing; 1 is its beginning
};
struct Sheet {
    std::vector<SheetFile> files;
    std::vector<SheetTrack> tracks;
    uint32_t lead_in = 0;                                          // sectors of the first file that lie before sector 0
};

// Consecutive sectors of the disc that come from one place.
struct Stretch {
    uint32_t first = 0, sectors = 0;                               // on the disc
    uint32_t track = 0;                                            // which one of the sheet's
    uint8_t index = 1;
    int32_t file = -1;                                             // -1: no file has them
    uint64_t offset = 0;                                           // of the first one in the file
    uint32_t stored = 0;                                           // how many sectors the files have before it
};

// Where everything is on the disc: the stretches follow each other from sector 0. False with a message when the sheet does not fit the files or itself.
bool lay_out(const Sheet& sheet, std::vector<Stretch>* stretches, std::vector<Track>* tracks, std::string* error);

std::unique_ptr<Disc> make_disc(Sheet sheet, Subchannel subchannel, std::string* error);

// How many sectors at the beginning of a file of whole sectors lie before 0:02:00, by the time in their headers. Nearly always none: images begin at sector 0.
uint32_t stored_lead_in(Source& source, uint32_t stride);

}  // namespace nue::legacy::disc
