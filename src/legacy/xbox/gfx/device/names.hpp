// Register addresses that more than one file uses, as offsets from the chip's base. Registers takes them whole: it keeps the low bits.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::gfx {

enum Address : uint32_t {
    kPmcEnable = 0x000200,
    kFifoRamht = 0x002210, kFifoRamfc = 0x002214, kFifoMode = 0x002504, kFifoPending = 0x002508,
    kFifoPush0 = 0x003200, kFifoPush1 = 0x003204, kFifoDmaPush = 0x003220, kFifoDmaState = 0x003228, kFifoDmaInstance = 0x00322C, kFifoPut = 0x003240, kFifoGet = 0x003244,
    kFifoReference = 0x003248, kFifoSubroutine = 0x00324C, kFifoPull0 = 0x003250, kFifoPull1 = 0x003254, kFifoEngine = 0x003280,
    kGraphStatusBits = 0x400100, kGraphSource = 0x400108, kGraphContextControl = 0x400144, kGraphContextUser = 0x400148, kGraphContextSwitch = 0x40014C, kGraphContextCache = 0x400160,
    kGraphTrappedAddress = 0x400704, kGraphTrappedData = 0x400708, kGraphSurface = 0x400710, kGraphFifo = 0x400720, kGraphRdiIndex = 0x400750, kGraphContextPointer = 0x400784,
    kGraphFence = 0x400B10, kGraphColorClear = 0x40186C, kGraphZetaClear = 0x401A88,
    kCrtcStart = 0x600800,
};

// Bits of the interrupt status registers.
inline constexpr uint32_t kPusherError = 0x00001000;                                                                                   // PFIFO
inline constexpr uint32_t kContextSwitch = 0x00001000, kGraphError = 0x00100000;                                                      // PGRAPH
inline constexpr uint32_t kAddressMask = 0x1FFFFFFC;                                                                                   // of put, get and jumps

// PGRAPH's surface register, 0x400710: the counters of the flips.
inline uint32_t flip_write(uint32_t surface) { return surface >> 20 & 7; }
inline uint32_t flip_read(uint32_t surface) { return surface >> 24 & 7; }
inline uint32_t flip_next(uint32_t counter, uint32_t surface) { const uint32_t modulo = surface >> 28 & 7; return modulo ? (counter + 1) % modulo : 0; }

}  // namespace nue::legacy::xbox::gfx
