// The addresses that belong to the processor, from 0xE0000000: the store queues, the arrays of its caches, the registers of the devices on its chip.
//
//   E0000000  4000000   the two store queues, 32 bytes each, by address bit 5; sent by `pref` (memory.cpp)
//   E4000000  C000000   nothing on the console. What the host puts in the arena (Machine::arena) is here
//   F0000000  8000000   the instruction cache, its address table, the operand cache, the tables of the address translation: as arrays
//   F8000000  8000000   registers: onchip()
//
// There are no caches here, so their arrays are always empty: they read as 0, which says that a line is neither valid nor waiting to be written, and writes are taken. Programs go through them for two things, to empty
// a cache line by line (nothing to do for data) and to make the processor forget old instructions, which here is the sign that new code is in memory.
#include "nue_legacy/dreamcast/bridge/machine.hpp"

#include "code_watch.hpp"
#include "nue/core.h"
#include "reports.hpp"
#include "values.hpp"

namespace nue::legacy::dreamcast {

using bridge::get;
using bridge::put;

namespace {
constexpr uint32_t kQueuesEnd = 0xE4000000u, kArrays = 0xF0000000u, kArraysEnd = 0xF8000000u;
// Which array: the top byte.
constexpr uint32_t kInstructionLines = 0xF0, kInstructionData = 0xF1, kInstructionPages = 0xF2, kInstructionPagesData = 0xF3, kDataPages = 0xF6, kDataPagesData = 0xF7;

uint8_t* in_queues(Context& ctx, uint32_t address, unsigned bytes) { return reinterpret_cast<uint8_t*>(ctx.sq) + (address & 0x3F & ~(bytes - 1)); }
}  // namespace

uint64_t Machine::read_chip(uint32_t address, unsigned bytes) {
    if (address < kQueuesEnd) return get(in_queues(context_, address, bytes), bytes);
    if (address >= kArrays && address < kArraysEnd) return 0;
    if (address < kArrays && !onchip_.find(address)) if (const uint8_t* p = memory_->host(address, bytes)) return get(p, bytes);
    const machine::HostFloatScope usual;
    return onchip_.read(address, bytes);
}
void Machine::write_chip(uint32_t address, uint64_t value, unsigned bytes) {
    if (address < kQueuesEnd) return put(in_queues(context_, address, bytes), value, bytes);
    if (address >= kArrays && address < kArraysEnd) return write_array(address, uint32_t(value));
    if (address < kArrays && !onchip_.find(address)) if (uint8_t* p = memory_->host(address, bytes)) return put(p, value, bytes);
    const machine::HostFloatScope usual;
    onchip_.write(address, value, bytes);
}

// An entry of the instruction cache's address table: bit 0 of the value says whether the line is valid, bits 10 and up are those of the address in memory, and the entry's own number (address bits 5 to 12) has bits 5 to 9.
void Machine::write_array(uint32_t address, uint32_t value) {
    switch (address >> 24) {
        case kInstructionLines: {
            if (value & 1) return;                                 // makes a line valid. Nobody does: the instructions would have to be written too
            const uint32_t line = physical((value & 0xFFFFFC00u) | (address & 0x3E0u));
            if (line >> 26 == 3) watch_->emptied(kRam + (line & (kRamBytes - 1)));
            else watch_->emptied();                                // cleared by its number alone, as programs clear all of them: which code was there is not known
            return;
        }
        case kInstructionData:
        case kInstructionPages: case kInstructionPagesData: case kDataPages: case kDataPagesData:
            if (reports_->chip.first(address >> 24))
                nue_log_write(NUE_LOG_WARN, "dreamcast.bridge", nullptr, 0, "the program writes %08X to %08X, %s, and that does nothing here (pr %08X)", unsigned(value), unsigned(address),
                              address >> 24 == kInstructionData ? "the instructions in the cache" : "the tables of the address translation (MMU)", unsigned(context_.pr));
            return;
        default: return;                                           // the operand cache
    }
}

}  // namespace nue::legacy::dreamcast
