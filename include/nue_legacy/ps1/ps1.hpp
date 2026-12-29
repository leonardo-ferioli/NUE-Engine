// What the modules of the PlayStation agree on. Only declarations: a module that includes this links none of the others.
//
// A program for this console is a driver of its hardware: Sony's libraries are linked into the game, are recompiled with it, and end in calls of the kernel in ROM and in device registers. So the kernel is
// ours (ps1/system) and every device is a mips::Device in the bridge's map, which gets time, interrupts and memory from a mips::Bus.
#pragma once

#include "nue_legacy/mips/abi.hpp"
#include "nue_legacy/mips/bus.hpp"
#include "nue_legacy/mips/device.hpp"

namespace nue::legacy::ps1 {

using Context = mips::R3000Context;

inline constexpr uint64_t kClock = 33868800;                   // cycles a second: guest time (mips::Clock) counts them. 768 for each sample of sound
inline constexpr uint32_t kRamBytes = 0x200000, kScratchpad = 0x1F800000, kScratchpadBytes = 0x400, kRom = 0x1FC00000, kRomBytes = 0x80000;

// Guest memory: physical addresses are offsets in the arena. The three views of the address space (0x00000000, 0x80000000, 0xA0000000) are the same bytes.
struct Memory {
    static constexpr bool big_endian = false;
    static constexpr bool has_devices = true;
    static constexpr uint32_t code_mask = 0x1FFFFFFFu;
    static constexpr uint32_t fold(uint32_t a) { return a & 0x1FFFFFFFu; }
    static constexpr bool is_device(uint32_t a) { return (a & 0x1FFFFFFFu) - 0x1F801000u < 0x2000u || a >= 0xFFFE0000u; }     // devices, and the cache control register at 0xFFFE0130
};
struct Env { using Context = ps1::Context; using Memory = ps1::Memory; static constexpr mips::Abi abi = mips::Abi::o32; };

// Interrupt lines: bits of I_STAT (0x1F801070).
enum Irq : unsigned { kIrqVBlank = 0, kIrqGpu = 1, kIrqCdrom = 2, kIrqDma = 3, kIrqTimer0 = 4, kIrqTimer1 = 5, kIrqTimer2 = 6, kIrqController = 7, kIrqSerial = 8, kIrqSpu = 9, kIrqLightpen = 10 };

// The status register of coprocessor 0 (Context::cop0_status), as far as a console without address translation uses it. Bits 0-5 are three pairs (interrupts on, user mode): the present one, the one before the last
// exception, and the one before that. An exception moves them up and turns interrupts off; `rfe` moves them down.
inline constexpr uint32_t kStatusEnabled = 1u << 0, kStatusLine = 1u << 10, kStatusIsolate = 1u << 16;        // interrupts on; the one line that all of them share; stores go to the cache only
inline constexpr uint32_t status_pushed(uint32_t status) { return (status & ~0x3Fu) | (status << 2 & 0x3Cu); }
inline constexpr uint32_t status_popped(uint32_t status) { return (status & ~0x0Fu) | (status >> 2 & 0x0Fu); }

// Objects that host functions find through ctx.services (mips::service<T>(ctx, kKernel)).
enum Service : unsigned { kMachine, kKernel, kUserService = 8, kServiceCount = 16 };

// The device at the other end of a DMA channel. Channels: 0 to the film decoder, 1 from it, 2 GPU, 3 disc drive, 4 sound, 5 expansion port, 6 clears an ordering table (no device).
class DmaPort {
public:
    virtual ~DmaPort() = default;
    virtual void dma_write(const uint32_t* words, uint32_t count) = 0;        // memory -> device
    virtual void dma_read(uint32_t* words, uint32_t count) = 0;               // device -> memory
    // How many words the device can take or give now; the controller waits for the rest. The film decoder and the disc drive need it.
    virtual uint32_t dma_ready(bool to_device) { (void)to_device; return UINT32_MAX; }
};

// Sound that comes from the disc drive and is mixed in the sound chip: audio tracks and ADPCM sectors. Stereo at 44100 Hz. The drive calls it as it reads (ps1/system), the chip implements it (ps1/audio).
class DiscAudio {
public:
    virtual ~DiscAudio() = default;
    virtual void cd_samples(const int16_t* stereo, uint32_t frames) = 0;
    // The payload of an ADPCM sector: its coding byte and the 18 groups of 128 bytes. The sound chip's side decodes and resamples.
    virtual void xa_sector(uint8_t coding, const uint8_t* groups) = 0;
    virtual void cd_volume(uint8_t left_to_left, uint8_t left_to_right, uint8_t right_to_left, uint8_t right_to_right) = 0;      // 0x80 = unchanged
    virtual void cd_stop() = 0;                                               // forgets what is queued
};

// The two controller ports, one byte at a time, as the serial line sees them. The registers of the line (ps1/input) and the kernel's own pad and card functions (ps1/system) both talk through it.
class ControllerPorts {
public:
    virtual ~ControllerPorts() = default;
    virtual void select(unsigned port) = 0;                                   // 0 or 1; begins an exchange
    virtual uint8_t exchange(uint8_t out, bool* acknowledge) = 0;             // 0xFF and no acknowledge when nobody answers
    virtual void deselect() = 0;
    // The memory card in the port as frames of 128 bytes, 0 to 1023. False: no card.
    virtual bool card_read(unsigned port, uint32_t frame, uint8_t out[128]) = 0;
    virtual bool card_write(unsigned port, uint32_t frame, const uint8_t in[128]) = 0;
    virtual bool card_changed(unsigned port) = 0;                             // since the last call
};

}  // namespace nue::legacy::ps1
