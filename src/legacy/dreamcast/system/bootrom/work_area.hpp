// The first 32 KiB of main memory, which belong to the boot ROM: its vectors, what it says about the console, and pieces of its state that programs were seen to look at. Research: dreamcast.md 5.2.
#pragma once

#include "nue_legacy/dreamcast/system/flash.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::bootrom {

inline constexpr uint32_t kWorkAreaBytes = 0x8000;                 // the disc's first sectors come behind it
inline constexpr uint32_t kConsoleId = 0x8C000068;

// Where the functions are. They are the addresses that the vectors have on the console: there are programs that jump to one without looking at its vector.
enum : uint32_t { kSystemInformation = 0x8C003C00, kFontService = 0x8C003D80, kFlashService = 0x8C003D00, kDiscService = 0x8C001000, kDiscServiceInside = 0x8C0010F0, kSystemService = 0x8C000800 };

void write_work_area(uint8_t low[kWorkAreaBytes], const Flash& flash);                          // all of it
void write_vectors(uint8_t low[kWorkAreaBytes]);
void write_identity(uint8_t low[kWorkAreaBytes], const Flash& flash);                           // 24 bytes from kConsoleId on: number, properties, settings

// The sum that a program makes over parts of the ROM's own state to know that nothing sits in between: 0 when it is as on the console.
int32_t work_area_sum(const uint8_t low[kWorkAreaBytes]);

}  // namespace nue::legacy::dreamcast::system::bootrom
