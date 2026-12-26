// Memory that the console's audio processor sees: one block, whose addresses for the processor are 32-bit distances from its start (0 = none).
#pragma once
#include "nue_legacy/xone/com.hpp"

namespace nue::legacy::xone::audio::apu {

inline constexpr uint32_t kFirst = 0x10000;                 // of the block; what comes before has no address
inline constexpr uint32_t kPrivate = 0x40000;               // at the end of the block, out of the title's reach: for the processor itself

HResult create_heap(uint64_t bytes);                        // once
void destroy_heap();                                        // everything in it goes; for tests
void* allocate(uint32_t bytes, uint32_t alignment);         // nullptr: no room, or no heap. Zeroed
void release(void* p);

uint8_t* base();                                            // the block, or nullptr
uint32_t block_bytes();                                     // whole, private part included
uint32_t private_part();                                    // its address
uint32_t to_apu(const void* p);                             // 0: not in the title's part
uint8_t* from_apu(uint32_t address, uint64_t bytes);        // nullptr: not whole in the title's part

}  // namespace nue::legacy::xone::audio::apu
