// Writes an ISO 9660 file system for files whose bytes come from elsewhere: descriptors, path tables, folders, and the sector where each file begins. ImageBuilder puts the bytes behind it, open() of a folder reads them when they are asked for.
//
//   0 to 15   empty (a console's own: licence, boot code)
//   16, 17    the volume descriptor and the one that ends the list
//   18 on     four path tables: two with the low byte first, two with the high byte first
//   then      the folders, from the root down, level by level; then the files, in the order given
//
// Names stay as they are given, whatever the standard thinks of their letters and length. Every record has the CD-ROM XA attributes that the discs of the PlayStation have.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nue::legacy::disc {

struct VolumeFile {
    std::string path;                                              // with either slash; one at the end makes it a folder without files
    uint32_t size = 0;
    uint8_t date[7] = {100, 1, 1, 0, 0, 0, 0};                     // as in a record: 2000-01-01
};

struct Volume {
    std::vector<uint8_t> head;                                     // the sectors before the first file
    std::vector<uint32_t> first;                                   // where each file begins; 0: it is not on the disc, because its path cannot be, or a later one took it
    uint32_t sectors = 0;                                          // of everything
};

Volume make_volume(const std::string& name, const std::vector<VolumeFile>& files);

}  // namespace nue::legacy::disc
