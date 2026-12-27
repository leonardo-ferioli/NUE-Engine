// What the modules of the Dreamcast agree on. Only declarations: a module that includes this links none of the others.
//
// A program for this console is a driver of its hardware: Sega's libraries are linked into the game, are recompiled with it, and end in six vectors of the boot ROM and in device registers. So the boot ROM's
// services are ours (dreamcast/system), and every device is a machine::Device in the bridge's map, which gets time, interrupts and memory from a machine::Bus. Its addresses are the physical ones, 29 bits.
//
// Who answers where (the program that puts the console together adds these ranges to the machine's map, and a range added later wins):
//
//   00000000  200000   boot ROM: the few words that programs read, and the font (system/bootrom)
//   00200000  20000    flash memory (system/flash)
//   005F6800  1500     system bus: interrupts, transfers, Maple (system/holly); inside of it 005F7000 100, the disc drive (system/gdrom), added after it
//   005F8000  2000     PowerVR2: registers, fog table, palette (gfx/core)
//   00600000  800      modem (net/modem), or the LAN adapter (net/adapter): one of the two is plugged in
//   00700000  8000     sound chip (audio); 00710000 C, its clock (system/holly)
//   00800000  800000   sound memory of 2 MiB, repeated (audio)
//   01000000  1000000  broadband adapter (net/adapter)
//   04000000  4000000  video memory: 04 and 06 in the order of textures, 05 and 07 in the order of the frame buffer, 8 MiB repeated in each (gfx/memory)
//   0C000000  4000000  main memory, 16 MiB repeated (bridge)
//   10000000  4000000  what the tile accelerator takes: polygons 10000000, pictures to convert 10800000, textures 11000000 and 13000000 (gfx/ta)
//   FF000000  1000000  on the processor's chip (system/onchip): in Machine::onchip(), at these addresses
#pragma once

#include "nue_legacy/machine/bus.hpp"
#include "nue_legacy/machine/device.hpp"
#include "nue_legacy/machine/serial.hpp"

#include <vector>

namespace nue::legacy::dreamcast {

inline constexpr uint64_t kClock = 200000000;                      // cycles a second: guest time (machine::Clock) counts them. The timers on the chip count a quarter of them and less
inline constexpr uint32_t kRam = 0x8C000000, kRamBytes = 0x01000000;                        // as programs see it; physical 0x0C000000, repeated up to 0x0FFFFFFF
inline constexpr uint32_t kProgram = 0x8C010000, kSystemArea = 0x8C008000, kStackTop = 0x8D000000;                      // where the boot file goes, and the first sectors of the disc
inline constexpr uint32_t kVideoRamBytes = 0x800000, kSoundRamBytes = 0x200000;
inline constexpr uint32_t kFpscrAtStart = 0x00040001;              // round towards zero, small numbers are zero
inline constexpr uint32_t physical(uint32_t address) { return address & 0x1FFFFFFFu; }      // of P0 to P3. 0xE0000000 and up is not physical

// Interrupt lines (Bus::raise). The first three groups are the bits of Holly's status registers.
enum Line : unsigned {
    // SB_ISTNRM: events
    kRenderDoneVideo = 0, kRenderDoneIsp = 1, kRenderDoneTsp = 2, kVBlankIn = 3, kVBlankOut = 4, kHBlank = 5, kYuvDone = 6, kOpaqueDone = 7, kOpaqueModifierDone = 8, kTranslucentDone = 9,
    kTranslucentModifierDone = 10, kPvrDmaDone = 11, kMapleDmaDone = 12, kMapleVBlankOver = 13, kGdDmaDone = 14, kAicaDmaDone = 15, kExt1DmaDone = 16, kExt2DmaDone = 17, kDevDmaDone = 18, kCh2DmaDone = 19,
    kSortDmaDone = 20, kPunchThroughDone = 21,
    // SB_ISTEXT: up until the device is served (lower)
    kGdRom = 32, kAica = 33, kModem = 34, kExpansion = 35,
    // SB_ISTERR
    kErrorTaParameters = 64 + 2, kErrorTaObjects = 64 + 3, kErrorMaple = 64 + 8, kErrorG1 = 64 + 12, kErrorG2 = 64 + 15,
    // on the processor's chip: up until their flag is cleared
    kTimer0 = 96, kTimer1 = 97, kTimer2 = 98, kDma0 = 100, kDma1 = 101, kDma2 = 102, kDma3 = 103, kSerialReceive = 104, kSerialSend = 105, kSerialError = 106, kWatchdog = 107,
};

// ---------------------------------------------------------------------------------------------------- the disc: loader -> system
// Addresses on the disc are frame addresses (FAD): the logical block + 150. A GD-ROM has a low density area, which any drive reads, and from FAD 45150 a high density one, where the program is.
struct GdTrack {
    uint8_t number = 1, control = 4;                               // control: 4 data, 0 audio
    bool high_density = false;                                     // in a CD: of the last session
    uint32_t first = 150, end = 150;                               // FAD; `end` is the one after the last
};
class GdDisc {
public:
    enum class Kind : uint8_t { gd_rom, cd_rom, cd_audio };
    virtual ~GdDisc() = default;
    virtual Kind kind() const = 0;
    virtual const std::vector<GdTrack>& tracks() const = 0;
    virtual uint32_t lead_out(bool high_density) const = 0;        // FAD
    virtual uint32_t boot_area() const = 0;                        // FAD of the first of the 16 sectors with the program's description: 45150, or the start of the last session of a CD
    // The 2048 bytes of data of a sector; the whole sector of 2352 bytes (audio: 588 stereo samples, little-endian). False beyond a track, or the wrong kind of it.
    virtual bool read_data(uint32_t fad, uint8_t out[2048]) = 0;
    virtual bool read_raw(uint32_t fad, uint8_t out[2352]) = 0;
};

// ---------------------------------------------------------------------------------------------------- sound of the disc: system (the drive) -> audio
class CdAudio {
public:
    virtual ~CdAudio() = default;
    // The next `frames` stereo samples at 44100 Hz: what the drive plays now, silence when it does not play. The sound chip asks as it makes its own.
    virtual void cd_samples(int16_t* stereo, uint32_t frames) = 0;
};

// ---------------------------------------------------------------------------------------------------- controllers: input -> system (Holly moves the frames by DMA)
class MapleBus {
public:
    virtual ~MapleBus() = default;
    // One frame to the port 0 to 3, as it lies in memory: a word with command, recipient, sender and length (words after it), then the data. The answer goes to `reply` (at most 256 words) in the same form.
    // Returns its length in words, 0 when nobody answers.
    virtual uint32_t exchange(unsigned port, const uint32_t* frame, uint32_t words, uint32_t reply[256]) = 0;
    virtual void light_gun(unsigned port, bool takes_the_bus) { (void)port; (void)takes_the_bus; }      // patterns 2 and 4 of a list
};
class BeamLatch {                                                  // gfx (SPG_TRIGGER_POS) <- the light gun of input, while it has the bus
public:
    virtual ~BeamLatch() = default;
    virtual void latch(uint16_t x, uint16_t y) = 0;                // where the gun points: dot and line of the picture
};

// ---------------------------------------------------------------------------------------------------- the drive -> Holly's DMA for the G1 bus
class GdData {
public:
    virtual ~GdData() = default;
    // Bytes that the drive has ready for a transfer, up to `bytes`. Returns how many were given; fewer: the transfer waits, and goes on when the drive raises kGdRom again.
    virtual uint32_t dma_read(uint8_t* out, uint32_t bytes) = 0;
};

}  // namespace nue::legacy::dreamcast
