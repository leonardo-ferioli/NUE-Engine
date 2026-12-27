// What the modules of the Saturn agree on. Only declarations: a module that includes this links none of the others.
//
// A program for this console is a driver of its hardware: Sega's libraries are linked into the game, are recompiled with it, and end in about twenty services of the BIOS, reached through pointers in memory, and
// in device registers. So those services are ours (saturn/system), and every device is a machine::Device in the bridge's map, which gets time, interrupts and memory from a machine::Bus. Two processors run the
// same memory; which one makes an access is Bus::cpu().
#pragma once

#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"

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

// ---------------------------------------------------------------------------------------------------- the picture's time: system/raster -> everybody
// What the beam does. One object for the whole console; the listeners are called on the guest's thread, in the order they were added.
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
    // A light gun saw the beam since the last call: at this dot and line.
    virtual bool latched(uint16_t* dot, uint16_t* line) { (void)dot; (void)line; return false; }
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
class InputCapture {                                               // the on-chip timers: system/onchip
public:
    virtual ~InputCapture() = default;
    virtual void capture(unsigned cpu) = 0;                        // a write to MINIT (cpu 1) or SINIT (cpu 0): how the processors call each other. The bridge sees the write
};

}  // namespace nue::legacy::saturn
