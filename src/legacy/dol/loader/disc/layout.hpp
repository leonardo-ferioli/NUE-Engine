// Where things are on a disc, and how large it is.
#pragma once
#include <cstdint>

namespace nue::legacy::dol::loader {

inline constexpr uint32_t kBootBytes = 0x440, kBi2Offset = 0x440, kBi2Bytes = 0x2000, kLoaderOffset = 0x2440;       // boot.bin, bi2.bin, apploader.img
inline constexpr uint32_t kDolOffset = 0x420, kFstOffset = 0x424, kFstSize = 0x428, kFstLargest = 0x42C;            // in boot.bin, divided by 4 on the Wii
inline constexpr uint32_t kLargestTable = 0x1800000;                    // it lies in the first memory, which has no more
// A read behind the last file succeeds as long as it is on the disc: games read in blocks of 32 bytes and more, and tools cut what is empty at the end of an image.
inline constexpr uint64_t kGameCubeDisc = 1459978240, kWiiDisc = 8511160320;        // the Wii's with two layers
// Files begin on a boundary that the drive needs for sound it plays itself, and that is a block of the Wii's encryption.
inline constexpr uint32_t kFileAlignment = 0x8000;

}  // namespace nue::legacy::dol::loader
