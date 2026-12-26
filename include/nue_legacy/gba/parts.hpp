// Game Boy Advance: the pieces that the machine is put together from. The picture, the sound, the keys and the serial port are modules that know neither processor nor
// bridge: they implement an interface of this file. The system module owns the registers and calls them; the program that runs a game makes the pieces it wants and
// hands them over (gba/system/console.hpp). A piece that is null is not there: its registers read as they do with nothing behind them.
#pragma once
#include <cstdint>
#include <span>

namespace nue::legacy::gba {

// Guest time: cycles of the processor since the start.
using Cycle = uint64_t;
inline constexpr uint32_t kClock = 1u << 24;                                                // per second
inline constexpr uint32_t kDotCycles = 4, kLineCycles = 1232, kBlankAt = 1008;              // the horizontal blank flag comes on this far into a line
inline constexpr uint32_t kLines = 228, kPictureLines = 160, kFrameCycles = kLines * kLineCycles, kWidth = 240, kHeight = 160;
inline constexpr Cycle kNever = ~Cycle(0);

// Bits of IE and IF.
enum Interrupt : uint16_t {
    kVBlank = 1 << 0, kHBlank = 1 << 1, kVCount = 1 << 2, kTimer0 = 1 << 3, kSerial = 1 << 7, kDma0 = 1 << 8, kKeypad = 1 << 12, kCartridge = 1 << 13,
};

// Registers are offsets from 0x04000000, 16 bits each: a wider or narrower access is split or merged by the system module.

class PictureUnit {
public:
    virtual ~PictureUnit() = default;
    // The memories stay where they are: 96 KiB, 1 KiB, 1 KiB. The guest writes them at any moment.
    virtual void attach(const uint8_t* video, const uint8_t* palette, const uint8_t* objects) = 0;
    virtual void reset() = 0;
    virtual void write(uint32_t offset, uint16_t value) = 0;                                // 0x000 to 0x054, without DISPSTAT and VCOUNT
    virtual uint16_t read(uint32_t offset) = 0;                                             // write-only ones read as 0
    virtual void line(uint32_t y) = 0;                                                      // composes a visible line from everything as it is now
    virtual void end_frame() = 0;                                                           // line 160 begins: the picture is complete
    virtual std::span<const uint16_t> picture() const = 0;                                  // the last complete one: kWidth * kHeight, red in bits 0 to 4, green, blue
};

class SoundUnit {
public:
    virtual ~SoundUnit() = default;
    virtual void reset() = 0;
    virtual void write(uint32_t offset, uint16_t value, Cycle now) = 0;                     // 0x060 to 0x09E, without the FIFOs
    virtual uint16_t read(uint32_t offset, Cycle now) = 0;
    virtual void fifo(uint32_t which, uint32_t word) = 0;                                   // 0 A, 1 B
    virtual uint32_t timer(uint32_t which, Cycle now) = 0;                                  // timer 0 or 1 overflowed. Bit n of the answer: FIFO n wants 16 bytes
    virtual void run(Cycle now) = 0;                                                        // makes the samples up to now
    virtual uint32_t rate() const = 0;                                                      // stereo frames per second: 32768 or what SOUNDBIAS says
    virtual size_t take(std::span<int16_t> interleaved) = 0;                                // frames that were made and not taken yet; from the guest's thread
};

class Keys {
public:
    virtual ~Keys() = default;
    virtual uint16_t held() = 0;                // bits 0 to 9 as in KEYINPUT, 1 = held. Asked once a frame, at the vertical blank
};

// What is behind the four pins of a cartridge (0x080000C4 to 0x080000C8) and beside them: clock, light sensor, gyroscope, rumble; and the accelerometer's registers.
class CartridgeDevice {
public:
    virtual ~CartridgeDevice() = default;
    virtual uint8_t pins(uint8_t out, uint8_t direction, Cycle now) = 0;                    // `direction`: 1 = the console drives the pin. The answer: the pins it does not drive
    virtual bool save_area(uint32_t offset, bool write, uint8_t& value, Cycle now) { (void)offset; (void)write; (void)value; (void)now; return false; }   // true: it took it
};

class SerialPort {
public:
    virtual ~SerialPort() = default;
    virtual void reset() = 0;
    virtual void write(uint32_t offset, uint16_t value, Cycle now) = 0;                     // 0x120 to 0x12A, 0x134, 0x140, 0x150 to 0x158
    virtual uint16_t read(uint32_t offset, Cycle now) = 0;
    virtual Cycle next(Cycle now) = 0;                                                      // when a transfer ends, or kNever
    virtual bool run(Cycle now) = 0;                                                        // true: raise kSerial
};

}  // namespace nue::legacy::gba
