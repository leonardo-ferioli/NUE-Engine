// The byte after 00 00 01 in MPEG-1, MPEG-2 and MPEG-4 part 2.
#pragma once
#include <cstdint>

namespace nue::legacy::host_video::mpeg {

enum Code : uint8_t { PictureHeader = 0x00, FirstSlice = 0x01, LastSlice = 0xAF, UserData = 0xB2, SequenceHeader = 0xB3, Extension = 0xB5 };        // of MPEG-1 and 2
enum ExtensionId : uint8_t { SequenceExtension = 1, SequenceDisplayExtension = 2, PictureCodingExtension = 8 };        // the first four bits after Extension

enum Code4 : uint8_t { FirstLayer = 0x20, LastLayer = 0x2F, VideoObjectPlane = 0xB6 };                                  // of MPEG-4

}  // namespace nue::legacy::host_video::mpeg
