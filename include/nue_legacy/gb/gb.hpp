// What the modules of the Game Boy agree on, and those of the Game Boy Color, which is the same machine with more registers. Only declarations: a module that includes this links none of the others.
//
// A game has no system to call: it reads and writes addresses, and writes commands to the cartridge at addresses of its ROM. Every part of the console is a machine::Device in the bridge's map, one byte at a time.
// Nothing here runs by itself: a device remembers the time up to which it has been simulated and catches up when it is touched, or when the clock says that its next event is due (machine::Event).
#pragma once

#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"

#include <cstdint>

namespace nue::legacy::gb {

enum class Model : uint8_t { original, pocket, super, color, advance };                     // which console the program finds; `advance`: a Game Boy Advance that runs a cartridge of the Color
inline constexpr bool is_color(Model m) { return m == Model::color || m == Model::advance; }

// Guest time (machine::Clock), in ticks of 2^23 Hz whatever the speed of the processor: a dot of the picture is always 2.
inline constexpr uint64_t kTicksPerSecond = 1u << 23;
inline constexpr uint32_t kTicksPerDot = 2, kTicksPerLine = 912, kLines = 154, kTicksPerFrame = kTicksPerLine * kLines;    // 140448: 59.7275 frames a second
inline constexpr uint32_t kWidth = 160, kHeight = 144;

// Interrupt lines (Bus::raise): bits of IF and IE.
enum Irq : unsigned { kIrqVBlank = 0, kIrqStat = 1, kIrqTimer = 2, kIrqSerial = 3, kIrqJoypad = 4 };

// Registers, by the names of the community's hardware.inc before its names changed.
enum Register : uint16_t {
    P1 = 0xFF00, SB = 0xFF01, SC = 0xFF02, DIV = 0xFF04, TIMA = 0xFF05, TMA = 0xFF06, TAC = 0xFF07, IF = 0xFF0F,
    NR10 = 0xFF10, NR11, NR12, NR13, NR14, NR21 = 0xFF16, NR22, NR23, NR24, NR30 = 0xFF1A, NR31, NR32, NR33, NR34, NR41 = 0xFF20, NR42, NR43, NR44, NR50 = 0xFF24, NR51, NR52, WAVE = 0xFF30,
    LCDC = 0xFF40, STAT, SCY, SCX, LY, LYC, DMA, BGP, OBP0, OBP1, WY, WX,
    KEY0 = 0xFF4C, KEY1 = 0xFF4D, VBK = 0xFF4F, BOOT = 0xFF50, HDMA1 = 0xFF51, HDMA2, HDMA3, HDMA4, HDMA5, RP = 0xFF56, BCPS = 0xFF68, BCPD, OCPS, OCPD, OPRI, SVBK = 0xFF70, PCM12 = 0xFF76, PCM34,
    IE = 0xFFFF,
};

class Bus : public machine::Bus {
public:
    // Ticks of a machine cycle: 8, or 4 while the Color's processor runs at double speed. The timer, the serial port and the transfer to object memory follow the processor; picture and sound do not.
    virtual uint32_t machine_cycle() const = 0;
};

// ---------------------------------------------------------------------------------------------------- the cartridge: system -> bridge
// The mapper: what the program sees at 0000-7FFF and A000-BFFF. A write there is a command.
class Mapper {
public:
    virtual ~Mapper() = default;
    virtual void write(uint16_t address, uint8_t value) = 0;       // 0000-7FFF. Banks change: the bridge asks again
    virtual unsigned bank(unsigned window) const = 0;              // of 16 KiB, shown at 0000 (window 0) and at 4000 (window 1), within the size of the ROM
    // The 8 KiB at A000. ram(): the bytes, when they are plain memory and enabled, so that the bridge can point at them; null: every access goes through the two functions below.
    virtual uint8_t* ram() = 0;
    virtual uint8_t read_ram(uint16_t address) = 0;
    virtual void write_ram(uint16_t address, uint8_t value) = 0;
};

// STOP: a deep sleep until a button is pressed, or on the Color, when it was asked for, a change of speed. system -> bridge
class StopUnit {
public:
    virtual ~StopUnit() = default;
    virtual void stop() = 0;
};
class ButtonListener {                                             // system (the end of that sleep) <- input
public:
    virtual ~ButtonListener() = default;
    virtual void button_pressed() = 0;                             // one of the eight, whichever rows the program selected
};

// What some cartridges have for the hands and the eye of the player: input (or the port) -> the mappers of system. Asked and told on the guest's thread, at Bus::now().
class CartridgeFeel {
public:
    virtual ~CartridgeFeel() = default;
    virtual void motor(bool on) { (void)on; }                      // each change; how strong it feels is the share of a frame that it was on
    virtual void tilt(float* right, float* down) { *right = 0; *down = 0; }                 // in units of gravity, from -1 to 1
    virtual bool picture(uint8_t grey[128 * 112]) { (void)grey; return false; }             // what the camera sees, 0 black; false: no camera
};

// ---------------------------------------------------------------------------------------------------- the system counter: system/timer -> audio, net
// One 16-bit counter that the processor's clock drives, whose upper byte is DIV. The timer, the sound's sequencer and the serial port are clocked by its bits, so a write to DIV touches all three.
class CounterListener {
public:
    virtual ~CounterListener() = default;
    virtual void counter_cleared(uint16_t before) = 0;             // a write to DIV: every bit that was 1 falls. Called after the listener was brought up to that time
    virtual void speed_changed() {}
};
class SystemCounter {
public:
    virtual ~SystemCounter() = default;
    virtual uint16_t counter() = 0;                                // now, in clock cycles of the processor (a quarter of a machine cycle)
    virtual uint64_t falls_at(unsigned bit) = 0;                   // the time at which this bit goes from 1 to 0 next
    virtual void add(CounterListener& listener) = 0;
};

// ---------------------------------------------------------------------------------------------------- picture memory: gfx -> the transfers of system
class PictureMemory {
public:
    virtual ~PictureMemory() = default;
    virtual void write_object(uint8_t index, uint8_t value) = 0;   // object memory, 0 to 159, also while the program may not reach it
    virtual void object_transfer(bool running) = 0;                // while it runs no objects are shown and the program reads FF
    virtual void write_video(uint16_t offset, uint8_t value) = 0;  // 0000 to 1FFF of the bank that VBK selects
};
class HBlankListener {                                             // gbc/system: the transfer that copies 16 bytes in each horizontal blank
public:
    virtual ~HBlankListener() = default;
    virtual void hblank() = 0;                                     // of a visible line, at its start
};

// ---------------------------------------------------------------------------------------------------- the picture: gfx -> port, tests
// A finished frame: for each pixel the colour that the program chose, 15 bits, red in the low ones (raster::Format::rgb5a1 with the top bit 1), rows without padding. On the original it is one of four greys; a
// port may show other colours for them: `shades` has the numbers 0 to 3 for every pixel, null on the Color.
struct Frame {
    const uint16_t* pixels = nullptr;                              // kWidth * kHeight
    const uint8_t* shades = nullptr;
    uint64_t number = 0;
    bool blank = false;                                            // the display is off, or was just switched on
};
class FrameSink {
public:
    virtual ~FrameSink() = default;
    virtual void frame(const Frame& frame) = 0;                    // at the end of the last visible line, and once in a frame's time while the display is off
};

}  // namespace nue::legacy::gb
