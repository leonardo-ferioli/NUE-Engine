// The registers of the devices on the processor's chip: where they are, how wide, which bits a program can change, and what they hold when a program begins. What a register does is in the file of the part it belongs to.
#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <set>

namespace nue::legacy::dreamcast::system::onchip {

// Names as Hitachi's manual and KallistiOS have them.
enum Address : uint32_t {
    // the processor itself
    kMmucr = 0xFF000010, kCcr = 0xFF00001C, kTra = 0xFF000020, kExpevt = 0xFF000024, kIntevt = 0xFF000028, kQacr0 = 0xFF000038, kQacr1 = 0xFF00003C,
    // the two counters for measuring
    kPmcr1 = 0xFF000084, kPmcr2 = 0xFF000088, kPmctr1h = 0xFF100004, kPmctr1l = 0xFF100008, kPmctr2h = 0xFF10000C, kPmctr2l = 0xFF100010,
    // the bus: refreshing memory, and the pins
    kRtcsr = 0xFF80001C, kRtcnt = 0xFF800020, kRtcor = 0xFF800024, kRfcr = 0xFF800028, kPctra = 0xFF80002C, kPdtra = 0xFF800030,
    // the first DMA channel; the others follow in steps of kDmaStep
    kSar0 = 0xFFA00000, kDar0 = 0xFFA00004, kDmatcr0 = 0xFFA00008, kChcr0 = 0xFFA0000C, kDmaStep = 0x10, kDmaor = 0xFFA00040,
    // clocks, watchdog
    kFrqcr = 0xFFC00000, kStbcr = 0xFFC00004, kWtcnt = 0xFFC00008, kWtcsr = 0xFFC0000C,
    // interrupts
    kIcr = 0xFFD00000, kIpra = 0xFFD00004, kIprb = 0xFFD00008, kIprc = 0xFFD0000C,
    // the first timer; the others follow in steps of kTimerStep
    kTstr = 0xFFD80004, kTcor0 = 0xFFD80008, kTcnt0 = 0xFFD8000C, kTcr0 = 0xFFD80010, kTimerStep = 0xC,
    // the serial port with queues
    kScsmr2 = 0xFFE80000, kScbrr2 = 0xFFE80004, kScscr2 = 0xFFE80008, kScftdr2 = 0xFFE8000C, kScfsr2 = 0xFFE80010, kScfrdr2 = 0xFFE80014, kScfcr2 = 0xFFE80018, kScfdr2 = 0xFFE8001C, kScsptr2 = 0xFFE80020,
    kSclsr2 = 0xFFE80024,
};

enum class Use : uint8_t {
    kept,                                                          // what the program writes, for the part that needs it, or for the program itself
    action,                                                        // its part answers
    shown,                                                         // only to be read
    idle,                                                          // kept, and nothing here depends on it
};
enum class Part : uint8_t { none, processor, performance, refresh, pins, dma, clocks, watchdog, interrupts, timers, serial, kCount };

struct Register {
    uint32_t address;
    uint8_t bytes;
    Use use;
    Part part;
    uint32_t bits;                                                 // the ones that a program can change. The others stay as they are at the start
    uint32_t start;                                                // as the boot ROM leaves it, or as after switching on where nobody has written that down
    const char* name;
};

class Registers {
public:
    explicit Registers(uint32_t report_limit);
    void reset();

    // For the parts: the value itself. `address` is one of the names above.
    uint32_t& operator[](uint32_t address) { return values_[index(address)]; }
    uint32_t operator[](uint32_t address) const { return values_[index(address)]; }

    const Register* find(uint32_t address) const;                  // null: there is none. `address` is a multiple of four
    // What a program writes there, as the register would keep it.
    static uint32_t cut(const Register& r, uint32_t value) { return (value & r.bits) | (r.start & ~r.bits); }

    // For the log, each once: an address without a register; a register that cannot be written; one that has no effect.
    void nobody(uint32_t address, bool write, uint32_t value, unsigned bytes);
    void only_shown(uint32_t address, uint32_t value);
    void idle(const Register& r, uint32_t value);
    // Something the program did there that a part does not follow: once for each `reason` (0 to 7).
    void refused(uint32_t address, unsigned reason, const char* why);

private:
    static constexpr uint32_t kCount = 32 * 64;                    // 32 blocks, 0x80000 apart, of at most 64 registers
    static constexpr uint32_t index(uint32_t address) { return (address >> 19 & 0x1F) << 6 | (address >> 2 & 0x3F); }

    std::array<uint32_t, kCount> values_{};
    std::array<uint8_t, kCount> which_{};                          // its place in the table + 1
    std::bitset<kCount> told_write_;
    std::array<uint8_t, kCount> told_reasons_{};
    std::set<uint64_t> told_nobody_;
    uint32_t report_limit_;
};

}  // namespace nue::legacy::dreamcast::system::onchip
