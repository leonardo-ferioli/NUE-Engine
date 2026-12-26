// Where things are in the address space of the Xbox.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox {

inline constexpr uint32_t kPage = 4096;
inline constexpr uint32_t kImageBase = 0x00010000;                                          // every executable
inline constexpr uint32_t kUserBegin = 0x00010000, kUserEnd = 0x7FFE0000;                   // the image, then what NtAllocateVirtualMemory gives
inline constexpr uint32_t kRamBegin = 0x80000000;                                           // all of RAM in a row: guest address = 0x80000000 + physical
inline constexpr uint32_t kRamRetail = 64u << 20, kRamDebug = 128u << 20;
inline constexpr uint32_t kSystemBegin = 0xD0000000, kSystemEnd = 0xE0000000;               // pool, kernel objects, stacks
inline constexpr uint32_t kWriteCombined = 0xF0000000, kWriteCombinedSize = 0x08000000;     // RAM again
inline constexpr uint32_t kHardware = 0xF8000000;                                           // from here on, devices

// Addresses that are not memory: the kernel's functions, functions of the host that the guest may call. The console has nothing here (development kits have memory).
inline constexpr uint32_t kExportFunctions = 0xB0000000;                                    // + 16 * ordinal
inline constexpr uint32_t kHostFunctions = 0xB0100000;

inline constexpr uint32_t kGfxBase = 0xFD000000, kGfxSize = 0x01000000;
inline constexpr uint32_t kApuBase = 0xFE800000, kApuSize = 0x00080000;
inline constexpr uint32_t kAc97Base = 0xFEC00000, kAc97Size = 0x00001000;
inline constexpr uint32_t kUsb0Base = 0xFED00000, kUsb1Base = 0xFED08000, kUsbSize = 0x00001000;
inline constexpr uint32_t kNetBase = 0xFEF00000, kNetSize = 0x00000400;

// Interrupt lines, as the wiring of the board numbers them. The kernel's vector is 0x30 + line and its level 26 - line.
enum Irq : uint32_t { kIrqTimer = 0, kIrqUsb0 = 1, kIrqGfx = 3, kIrqNet = 4, kIrqApu = 5, kIrqAc97 = 6, kIrqUsb1 = 9, kIrqSmbus = 11, kIrqSystemController = 12, kIrqIde = 14 };

}  // namespace nue::legacy::xbox
