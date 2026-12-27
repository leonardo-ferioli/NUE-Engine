// What the modules of the Saturn agree on. Only declarations: a module that includes this links none of the others.
//
// A program for this console is a driver of its hardware: Sega's libraries are linked into the game, are recompiled with it, and end in about twenty services of the BIOS, reached through pointers in memory, and
// in device registers. So those services are ours (saturn/system), and every device is a machine::Device in the bridge's map, which gets time, interrupts and memory from a machine::Bus. Two processors run the
// same memory; which one makes an access is Bus::cpu().
//
// Who answers where (physical addresses; the program that puts the console together adds these ranges to the machine's map, and a range added later wins):
//
//   00000000  the BIOS              nobody: its services are host functions at addresses inside it (system/bios). Reads give 0 and are logged
//   00100000  80, repeated to 0017FFFF     system manager (system/smpc), at odd addresses
//   00180000  10000, repeated to 001FFFFF  the console's own backup memory (system/bios): 32 KiB at odd addresses, even ones read FF
//   00200000  100000                work memory (bridge); 00300000 reads as nobody
//   01000000, 01800000              MINIT, SINIT, 800000 each (bridge, InputCapture)
//   02000000  2000000               cartridge: memory of 1 or 4 MiB, or a ROM (system/cdblock, cartridge.cpp)
//   04000000  1000000               cartridge: battery memory (system/bios); its last byte, 04FFFFFF, says what is plugged in and is the cartridge's that is there
//   05800000  100000                CD block (system/cdblock); inside of it 05825000 and 05895000, the modem (net), added after it
//   05A00000  80000, repeated to 05AFFFFF; 05B00000 1000      sound memory and the sound chip's registers (audio)
//   05C00000  80000, 05C80000 40000, 05D00000 18      VDP1: memory, the frame buffer that is drawn, registers (gfx/vdp1)
//   05E00000  80000, repeated; 05F00000 1000, repeated to 05F7FFFF; 05F80000 200      VDP2: memory, colour memory, registers (gfx/vdp2)
//   05FE0000  100                   system control unit (system/scu)
//   06000000  100000, repeated to 07FFFFFF  work memory (bridge)
//   FFFFFE00  200                   on each processor's chip (system/onchip): not in the map, Machine::set_onchip
#pragma once

#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"
#include "nue_legacy/machine/endian.hpp"
#include "nue_legacy/machine/serial.hpp"

#include <vector>

namespace nue::legacy::saturn {

// Guest time (machine::Clock) counts cycles of the SH-2s. How many there are in a second depends on the picture's width, which the program chooses (Raster::clock).
inline constexpr uint32_t kHighRam = 0x06000000, kLowRam = 0x00200000, kRamBytes = 0x100000;                             // two work memories of 1 MiB
inline constexpr uint32_t kSystemArea = 0x06002000;                // where the first sectors of the disc go
inline constexpr uint32_t physical(uint32_t address) { return address & 0x07FFFFFFu; }      // bits 28 and 27 are not connected, 31 to 29 say how the cache is used

// Interrupt lines (Bus::raise). 0 to 31: bits of the SCU's IST and IMS, for the master.
enum Line : unsigned {
    kVBlankIn = 0, kVBlankOut = 1, kHBlankIn = 2, kTimer0 = 3, kTimer1 = 4, kDspEnd = 5, kSoundRequest = 6, kSystemManager = 7, kPad = 8, kDma2End = 9, kDma1End = 10, kDma0End = 11, kDmaIllegal = 12,
    kDrawEnd = 13, kCdBlock = 16, kExternal1 = 17,                  // 16 to 31: the A bus
    kNmi = 32,                                                     // to the master: the reset button, the end of a clock change
    kSlaveVBlank = 33, kSlaveHBlank = 34,                          // to the slave, which has no SCU: up as long as the blank lasts (lower)
    // On each processor's chip: onchip(cpu, kDivider), ... Up until their flag is cleared
    kOnChip = 64, kOnChipLines = 16,
};
enum OnChipLine : unsigned { kDivider, kDmac0, kDmac1, kWatchdog, kSerialError, kSerialReceive, kSerialSend, kSerialEnd, kTimerCapture, kTimerCompare, kTimerOverflow };
inline constexpr unsigned onchip(unsigned cpu, OnChipLine line) { return kOnChip + cpu * kOnChipLines + line; }

class Bus : public machine::Bus {
public:
    virtual unsigned cpu() const = 0;                              // 0 master, 1 slave: whose access is being answered. 0 for a transfer
};

// Everything behind the SCU sits on buses of 16 bits: both picture processors, the sound chip, the CD block, cartridges. An access of four bytes is two of two there, high half first, whoever makes it: a processor,
// a transfer, a whole block. So a device of those is one of these and writes the two functions; no bridge and no transfer has to know. A device that is not so simple (the CD block's data register, read in 32 bits)
// answers read() itself. What a byte does is the device's business: writes of one byte to registers of the picture processors do nothing, to their memory they work.
class HalfDevice : public machine::Device {
public:
    virtual uint16_t read_half(uint32_t address, unsigned bytes) = 0;                       // bytes: 1 or 2
    virtual void write_half(uint32_t address, uint16_t value, unsigned bytes) = 0;
    uint64_t read(uint32_t address, unsigned bytes) override {
        if (bytes < 4) return read_half(address, bytes);
        const uint32_t high = read_half(address, 2);
        return high << 16 | read_half(address + 2, 2);
    }
    void write(uint32_t address, uint64_t value, unsigned bytes) override {
        if (bytes < 4) return write_half(address, uint16_t(value), bytes);
        write_half(address, uint16_t(value >> 16), 2);
        write_half(address + 2, uint16_t(value), 2);
    }
    // In units of the bus. A device with memory answers these by a copy.
    void write_block(uint32_t address, const uint8_t* bytes, uint32_t count, bool) override {
        uint32_t at = 0;
        for (; at + 2 <= count; at += 2) write_half(address + at, machine::load_be<uint16_t>(bytes + at), 2);
        if (at < count) write_half(address + at, bytes[at], 1);
    }
    void read_block(uint32_t address, uint8_t* bytes, uint32_t count, bool) override {
        uint32_t at = 0;
        for (; at + 2 <= count; at += 2) machine::store_be(bytes + at, read_half(address + at, 2));
        if (at < count) bytes[at] = uint8_t(read_half(address + at, 1));
    }
};

// ---------------------------------------------------------------------------------------------------- the picture's time: system/raster -> everybody
// What the beam does. One object for the whole console; the listeners are called on the guest's thread, in the order they were added. At the start of a line line_begins comes first, then vblank_in or vblank_out.
class RasterListener {
public:
    virtual ~RasterListener() = default;
    virtual void line_begins(unsigned line) { (void)line; }        // 0: the first visible one
    virtual void hblank_in(unsigned line) { (void)line; }          // after the visible dots of the line
    virtual void vblank_in() {}                                    // the first line that is not visible begins: the picture is complete
    virtual void vblank_out() {}                                   // the last line of the frame begins
    virtual void clock_changed() {}                                // Raster::clock is another one
};
class Raster {
public:
    struct Mode { bool wide = false; /* 352 or 704 dots: the faster clock */ uint16_t lines = 224; bool interlaced = false; };
    virtual ~Raster() = default;
    virtual void add(RasterListener& listener) = 0;
    virtual void set_mode(const Mode& mode) = 0;                   // from the next frame on. The picture processor calls it when TVMD changes
    virtual bool pal() const = 0;
    virtual uint32_t clock() const = 0;                            // cycles a second: 26874100, 28636360; 26687500, 28437500 for PAL
    virtual uint32_t cycles_per_line() const = 0;
    virtual unsigned line() = 0;                                   // now
    virtual unsigned dot() = 0;                                    // of the line, visible ones first
    virtual bool in_vblank() = 0;
    virtual bool in_hblank() = 0;
    virtual bool odd_field() const = 0;
    virtual uint64_t frame() const = 0;                            // counts frames
};

// ---------------------------------------------------------------------------------------------------- the disc: loader -> system/cdblock
// Addresses are frame addresses (FAD): the logical block + 150.
struct CdTrack { uint8_t number = 1, control = 0x41; /* as in the table of contents: 0x41 data, 0x01 audio */ uint32_t first = 150, end = 150; };
class CdDisc {
public:
    virtual ~CdDisc() = default;
    virtual const std::vector<CdTrack>& tracks() const = 0;
    virtual uint32_t lead_out() const = 0;
    // The whole sector of 2352 bytes: sync, header, subheader, data as the disc has them, made up when the image keeps only the data; audio as 588 stereo samples, little-endian.
    virtual bool read_raw(uint32_t fad, uint8_t out[2352]) = 0;
};

// ---------------------------------------------------------------------------------------------------- sound of the disc: system/cdblock -> audio
class CdAudio {
public:
    virtual ~CdAudio() = default;
    virtual void cd_samples(int16_t* stereo, uint32_t frames) = 0; // the next ones at 44100 Hz, silence when nothing plays. The sound chip asks as it makes its own
};

// ---------------------------------------------------------------------------------------------------- controllers: input -> system/smpc
class PeripheralPort {
public:
    virtual ~PeripheralPort() = default;
    // What the port says when the console asks for its devices (INTBACK): the byte for the port, then for each device its byte and its data. Returns the length, at most 128.
    virtual uint32_t report(uint8_t out[128]) = 0;
    // The seven lines when the program drives them itself: `outputs` says which ones it drives, `driven` with what. Returns all seven.
    virtual uint8_t exchange(uint8_t outputs, uint8_t driven) = 0;
    // A light gun saw the beam since the last call: at this dot and line. The system manager asks at every vertical blank and hands it to the BeamLatch when the program allowed it (EXLE).
    virtual bool latched(uint16_t* dot, uint16_t* line) { (void)dot; (void)line; return false; }
};
class BeamLatch {                                                  // gfx/vdp2: HCNT and VCNT, while EXTEN says that they are latched from outside
public:
    virtual ~BeamLatch() = default;
    virtual void latch(uint16_t dot, uint16_t line) = 0;
};

// ---------------------------------------------------------------------------------------------------- what the system manager switches on and off
class SoundProcessor {                                             // saturn/audio
public:
    virtual ~SoundProcessor() = default;
    virtual void set_running(bool on) = 0;                         // SNDON, SNDOFF. On: it starts from the vectors at the beginning of sound memory
};
class SlaveSwitch {                                                // the bridge
public:
    virtual ~SlaveSwitch() = default;
    virtual void set_slave_running(bool on) = 0;                   // SSHON, SSHOFF. On: from the address in 0x06000250, with the slave's stack and vector table
};
class Resettable {                                                 // VDP1, VDP2, SCU, sound chip: a change of the system clock puts their registers back
public:
    virtual ~Resettable() = default;
    virtual void reset() = 0;
};
class InputCapture {                                               // the on-chip timers: system/onchip
public:
    virtual ~InputCapture() = default;
    virtual void capture(unsigned cpu) = 0;                        // a write to MINIT (cpu 1) or SINIT (cpu 0): how the processors call each other. The bridge sees the write
};

}  // namespace nue::legacy::saturn
