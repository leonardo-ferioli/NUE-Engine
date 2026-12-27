// Nintendo DS: the pieces that the machine is put together from. Video, sound, input and the wireless chip are modules that know neither processors nor bridge: they
// implement an interface of this file. The system module owns what is left of the registers and calls them; the program that runs a game makes the pieces it wants and
// hands them over (nds/system/console.hpp). A piece that is null is not there.
#pragma once
#include "nue_legacy/nds/banks.hpp"

#include <cstdint>
#include <span>

namespace nue::legacy::nds {

// Guest time: cycles of the system clock since the start. The ARM9 runs at twice that.
using Cycle = uint64_t;
inline constexpr uint32_t kClock = 33513982;                                                // per second
inline constexpr uint32_t kLineCycles = 2130, kBlankAt9 = 1606, kBlankAt7 = 1613, kLines = 263, kPictureLines = 192, kFrameCycles = kLines * kLineCycles, kWidth = 256, kHeight = 192;
inline constexpr Cycle kNever = ~Cycle(0);

enum Processor : uint32_t { kArm9 = 0, kArm7 = 1 };

// Bits of IE and IF.
enum Interrupt : uint32_t {
    kVBlank = 1u << 0, kHBlank = 1u << 1, kVCount = 1u << 2, kTimer0 = 1u << 3, kClockInterrupt = 1u << 7, kDma0 = 1u << 8, kKeypad = 1u << 12, kSlot2 = 1u << 13,
    kIpcSync = 1u << 16, kFifoEmpty = 1u << 17, kFifoFilled = 1u << 18, kCardDone = 1u << 19, kCardLine = 1u << 20, kGeometry = 1u << 21, kLid = 1u << 22, kSerialBus = 1u << 23,
    kWireless = 1u << 24,
};

// Everything a unit may see of the machine's memory. The bytes belong to the bridge and stay where they are.
struct VideoMemory {
    std::array<uint8_t*, kBanks> banks{};
    const uint8_t* palettes = nullptr;          // 2 KiB: engine A backgrounds, A objects, B backgrounds, B objects
    const uint8_t* objects = nullptr;           // 2 KiB: engine A, engine B
};

class VideoUnit {
public:
    virtual ~VideoUnit() = default;
    virtual void attach(const VideoMemory& memory) = 0;
    virtual void reset() = 0;
    // `address` as the ARM9 sees it: 0x04000000 to 0x0400006C, 0x04000304, 0x04000320 to 0x040006A3, 0x04001000 to 0x0400106C. Not DISPSTAT, VCOUNT and DMA. Aligned, 1, 2
    // or 4 bytes. The geometry engine is in step with `now` when something of it is read.
    virtual void write(uint32_t address, uint32_t value, uint32_t bytes, Cycle now) = 0;
    virtual uint32_t read(uint32_t address, uint32_t bytes, Cycle now) = 0;
    // Cycles that whoever wrote or read last has to wait, because the geometry queue was full. Asked after each access to 0x04000400 to 0x040005FF: the system module takes
    // them from the processor (Machine::spend), or from the DMA that wrote.
    virtual uint32_t take_stall() { return 0; }
    virtual void banks(const std::array<uint8_t, kBanks>& registers) = 0;                   // VRAMCNT_A to I changed
    virtual void wrote_bank(uint32_t bank, uint32_t offset, uint32_t bytes) = 0;            // the guest or a DMA wrote there: what was decoded from it is stale
    virtual void line(uint32_t y) = 0;                                                      // composes line y of both screens, 0 to 191, from everything as it is now
    virtual void end_frame() = 0;                                                           // line 192 begins: both pictures are complete, SWAP_BUFFERS takes effect
    virtual void render_3d() = 0;                                                           // line 214 begins: the polygons that were swapped are drawn, for the next frame
    // The main memory display feed (DISPCNT mode 3) and the capture unit's second source: words that DMA start mode 4 sends.
    virtual void feed(uint32_t word) = 0;
    // The geometry queue: a level, kGeometry is raised while it is true; and whether DMA start mode 7 may send its next 112 words.
    virtual bool geometry_interrupt(Cycle now) = 0;
    virtual bool geometry_wants_dma(Cycle now) = 0;
    virtual Cycle next(Cycle now) = 0;                                                      // when either of the two changes by itself, or kNever
    // The last complete pictures, upper and lower screen: kWidth * kHeight, R G B A bytes, from the six bits of each channel (v << 2 | v >> 4).
    virtual std::span<const uint32_t> picture(uint32_t screen) const = 0;
};

// The sample data of the sound unit lies in main memory, which the capture units also write.
class SoundMemory {
public:
    virtual ~SoundMemory() = default;
    virtual uint32_t read(uint32_t address) = 0;                                            // a word, as the ARM7 sees it
    virtual void write(uint32_t address, uint32_t word) = 0;
};
class SoundUnit {
public:
    virtual ~SoundUnit() = default;
    virtual void attach(SoundMemory& memory) = 0;
    virtual void reset() = 0;
    virtual void write(uint32_t address, uint32_t value, uint32_t bytes, Cycle now) = 0;    // 0x04000400 to 0x0400051F, and POWCNT2 (0x04000304)
    virtual uint32_t read(uint32_t address, uint32_t bytes, Cycle now) = 0;
    virtual void run(Cycle now) = 0;                                                        // one stereo frame every 1024 cycles
    virtual size_t take(std::span<int16_t> interleaved) = 0;                                // frames made and not taken yet: 32728.498 a second
};

// What hangs on the serial bus of the ARM7 (SPICNT): 0 power management, 1 firmware flash, 2 touch controller.
class SerialDevice {
public:
    virtual ~SerialDevice() = default;
    virtual uint8_t transfer(uint8_t out, bool last) = 0;                                   // `last`: the device is deselected after this byte
};

struct KeyState { uint16_t held = 0; };         // 1 = held: A B Select Start Right Left Up Down R L in bits 0 to 9, X 10, Y 11
struct TouchState { bool touching = false; uint8_t x = 0, y = 0; };                         // pixels of the lower screen
class InputSource {
public:
    virtual ~InputSource() = default;
    virtual KeyState keys() = 0;                // asked once a frame, at the vertical blank
    virtual TouchState touch() = 0;
    virtual int16_t microphone(Cycle now) = 0;  // the sample at that moment
    virtual bool lid_closed() { return false; }
};

class WirelessUnit {
public:
    virtual ~WirelessUnit() = default;
    virtual void reset() = 0;
    virtual void write(uint32_t offset, uint16_t value, Cycle now) = 0;                     // from 0x04800000: registers and the 8 KiB from 0x4000 on
    virtual uint16_t read(uint32_t offset, Cycle now) = 0;
    virtual Cycle next(Cycle now) = 0;
    virtual bool run(Cycle now) = 0;                                                        // true: raise kWireless
};

}  // namespace nue::legacy::nds
