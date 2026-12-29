// The slow way to memory: every address that generated code does not find in main memory at 0x8C000000 by itself. The program's accesses (sh::Host) and those of devices that move data (machine::Bus) come together here.
//
//   0xE0000000 and up     the processor's own: chip.cpp
//   0x7C000000            the operand cache as 8 KiB of memory, while the program has it so
//   everything else       three bits of the address choose a view (cached, not cached, ...) of the same 29 bits. What is there is main memory, repeated four times, or a device
//
// Devices run in the host's floating point mode, whoever asks them.
#include "nue_legacy/dreamcast/bridge/machine.hpp"

#include "nue/core.h"
#include "reports.hpp"
#include "values.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast {

using bridge::get;
using bridge::put;

namespace {

constexpr uint32_t kChip = 0xE0000000u;                            // from here up addresses are not physical
constexpr uint32_t kBootRomEnd = 0x00200000u;
constexpr uint32_t kCcrOn = 1u << 0, kCcrMemory = 1u << 5, kCcrBankBit25 = 1u << 7;                    // OCE, ORA, OIX
constexpr uint32_t kQueueBytes = 32;

constexpr bool main_memory(uint32_t at) { return at >> 26 == 3; }
constexpr uint32_t in_main_memory(uint32_t at) { return at & (kRamBytes - 1); }

// Who asks, in the log, while a transfer is under way.
class Asking {
public:
    Asking(const char** who, const char* name) : who_(who), before_(*who) { *who = name; }
    ~Asking() { *who_ = before_; }
    Asking(const Asking&) = delete;
    Asking& operator=(const Asking&) = delete;
private:
    const char** who_;
    const char* before_;
};

}  // namespace

// ---------------------------------------------------------------------------------------------------- by physical address
uint64_t Machine::read_physical(uint32_t at, unsigned bytes) {
    if (main_memory(at)) {
        const uint8_t* memory = base() + kRam;
        const uint32_t offset = in_main_memory(at);
        if (offset + bytes <= kRamBytes) return get(memory + offset, bytes);
        uint64_t value = 0;                                        // across the end: the memory begins again there
        for (unsigned i = 0; i < bytes; ++i) value |= uint64_t(memory[in_main_memory(at + i)]) << 8 * i;
        return value;
    }
    if (at < kBootRomEnd && devices_.find(at) && reports_->rom.first(at))
        nue_log_write(NUE_LOG_INFO, "dreamcast.bridge", nullptr, 0, "%s reads the boot ROM at %08X (%u bytes, pr %08X)", asker_, unsigned(at), bytes, unsigned(context_.pr));
    const machine::HostFloatScope usual;
    return devices_.read(at, bytes);
}
void Machine::write_physical(uint32_t at, uint64_t value, unsigned bytes) {
    if (main_memory(at)) {
        uint8_t* memory = base() + kRam;
        const uint32_t offset = in_main_memory(at);
        if (offset + bytes <= kRamBytes) return put(memory + offset, value, bytes);
        for (unsigned i = 0; i < bytes; ++i) memory[in_main_memory(at + i)] = uint8_t(value >> 8 * i);
        return;
    }
    const machine::HostFloatScope usual;
    devices_.write(at, value, bytes);
}
void Machine::put_block(uint32_t at, const uint8_t* bytes, uint32_t count) {
    while (count && main_memory(at)) {
        const uint32_t offset = in_main_memory(at), part = std::min(count, kRamBytes - offset);
        std::memmove(base() + kRam + offset, bytes, part);         // the bytes can be the guest's own
        at += part;
        bytes += part;
        count -= part;
    }
    if (!count) return;
    const machine::HostFloatScope usual;
    devices_.write_block(at, bytes, count, Memory::big_endian);
}

void Machine::unclaimed(uint32_t address, uint64_t value, unsigned bytes, bool write) {
    if (!reports_->unclaimed.first(uint64_t(write) << 32 | address)) return;
    const char* more = reports_->unclaimed.full() ? ". There are too many of these: the next ones are not written down" : "";
    if (write) nue_log_write(NUE_LOG_WARN, "dreamcast.bridge", nullptr, 0, "%s writes %llX to %08X, %s, and nobody is there (%u bytes, pr %08X)%s", asker_, static_cast<unsigned long long>(value), unsigned(address), bridge::area_name(address), bytes, unsigned(context_.pr), more);
    else nue_log_write(NUE_LOG_WARN, "dreamcast.bridge", nullptr, 0, "%s reads %08X, %s, and nobody is there (%u bytes, pr %08X)%s", asker_, unsigned(address), bridge::area_name(address), bytes, unsigned(context_.pr), more);
}

// ---------------------------------------------------------------------------------------------------- the cache as memory
void Machine::cache_control(uint32_t ccr) {
    ccr_ = ccr;
    context_.scratch = (ccr & (kCcrOn | kCcrMemory | kCcrBankBit25)) == (kCcrOn | kCcrMemory) ? scratch_ : nullptr;          // the way that generated code goes by itself (Memory::inner)
}
// Two banks of 4 KiB, by address bit 13 or 25, and each of them again and again in its half. An address that is not a multiple of its size faults on the console; here its low bits do not count.
uint8_t* Machine::cache_memory(uint32_t address, unsigned bytes) {
    if (address >> 26 != 0x1F || (ccr_ & (kCcrOn | kCcrMemory)) != (kCcrOn | kCcrMemory)) return nullptr;
    const uint32_t bank = ((ccr_ & kCcrBankBit25) ? address >> 13 : address >> 1) & 0x1000;
    return scratch_ + (bank | (address & 0xFFF & ~(bytes - 1)));
}

// ---------------------------------------------------------------------------------------------------- sh::Host: the program
// A pair of floating point registers is two accesses, the first register at the lower address. It comes in the high half.
uint64_t Machine::read(Context& ctx, uint32_t address, unsigned bytes) {
    if (bytes == 8) {
        const uint64_t first = read(ctx, address, 4);
        return first << 32 | uint32_t(read(ctx, address + 4, 4));
    }
    if (address >= kChip) return read_chip(address, bytes);
    if (const uint8_t* p = cache_memory(address, bytes)) return get(p, bytes);
    return read_physical(physical(address), bytes);
}
void Machine::write(Context& ctx, uint32_t address, uint64_t value, unsigned bytes) {
    if (bytes == 8) {
        write(ctx, address, value >> 32, 4);
        return write(ctx, address + 4, uint32_t(value), 4);
    }
    if (address >= kChip) return write_chip(address, value, bytes);
    if (uint8_t* p = cache_memory(address, bytes)) return put(p, value, bytes);
    write_physical(physical(address), value, bytes);
}
// Address bit 5 says which queue; bits 5 to 25 go into the address where it is sent, and QACR gives the three above them.
void Machine::prefetch(Context& ctx, uint8_t*, uint32_t address) {
    const unsigned queue = address >> 5 & 1;
    put_block(queue_area_[queue] | (address & 0x03FFFFE0u), reinterpret_cast<const uint8_t*>(ctx.sq) + queue * kQueueBytes, kQueueBytes);
}

// ---------------------------------------------------------------------------------------------------- machine::Bus: devices that move data. Views are folded here too: a program writes them into the registers of a transfer
uint64_t Machine::read(uint32_t address, unsigned bytes) {
    const Asking transfer(&asker_, "a transfer");
    if (bytes == 8) return read(context_, address, 8);
    return address >= kChip ? read_chip(address, bytes) : read_physical(physical(address), bytes);
}
void Machine::write(uint32_t address, uint64_t value, unsigned bytes) {
    const Asking transfer(&asker_, "a transfer");
    if (bytes == 8) return write(context_, address, value, 8);
    if (address >= kChip) return write_chip(address, value, bytes);
    write_physical(physical(address), value, bytes);
}
uint8_t* Machine::memory(uint32_t address, uint32_t bytes) {
    if (address >= kChip || !main_memory(physical(address)) || bytes > kRamBytes - in_main_memory(address)) return nullptr;
    return base() + kRam + in_main_memory(address);
}
void Machine::write_block(uint32_t address, const uint8_t* bytes, uint32_t count) {
    const Asking transfer(&asker_, "a transfer");
    if (address < kChip) return put_block(physical(address), bytes, count);
    const machine::HostFloatScope usual;
    onchip_.write_block(address, bytes, count, Memory::big_endian);
}
void Machine::read_block(uint32_t address, uint8_t* bytes, uint32_t count) {
    const Asking transfer(&asker_, "a transfer");
    const machine::HostFloatScope usual;
    if (address >= kChip) return onchip_.read_block(address, bytes, count, Memory::big_endian);
    uint32_t at = physical(address);
    while (count && main_memory(at)) {
        const uint32_t offset = in_main_memory(at), part = std::min(count, kRamBytes - offset);
        std::memmove(bytes, base() + kRam + offset, part);
        at += part;
        bytes += part;
        count -= part;
    }
    if (count) devices_.read_block(at, bytes, count, Memory::big_endian);
}

}  // namespace nue::legacy::dreamcast
