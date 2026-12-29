// What the tests of the devices on the processor's chip share: the console around them. Lines go through the real `Interrupts`, with a part of the test in Holly's place, and come back to the chip as in the console.
// Registers are written by their whole address, with the width that programs use; guest time is counted by the test.
#pragma once

#include "machine/support/test_bus.hpp"
#include "nue/core.h"
#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/dreamcast/system/interrupts.hpp"
#include "nue_legacy/dreamcast/system/onchip.hpp"
#include "nue_test.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::dreamcast::test {

using machine::test::TestBus;

inline constexpr uint32_t kMemory = 0x0C000000;                    // main memory, by its physical address

// Registers, as KallistiOS and Hitachi's manual name them.
enum Reg : uint32_t {
    MMUCR = 0xFF000010, CCR = 0xFF00001C, TRA = 0xFF000020, EXPEVT = 0xFF000024, INTEVT = 0xFF000028, PVR = 0xFF000030, QACR0 = 0xFF000038, QACR1 = 0xFF00003C, PRR = 0xFF000044,
    PMCR1 = 0xFF000084, PMCR2 = 0xFF000088, PMCTR1H = 0xFF100004, PMCTR1L = 0xFF100008, PMCTR2H = 0xFF10000C, PMCTR2L = 0xFF100010,
    BBRA = 0xFF200008, BCR1 = 0xFF800000, RTCSR = 0xFF80001C, RTCNT = 0xFF800020, RTCOR = 0xFF800024, RFCR = 0xFF800028, PCTRA = 0xFF80002C, PDTRA = 0xFF800030,
    SAR = 0xFFA00000, DAR = 0xFFA00004, DMATCR = 0xFFA00008, CHCR = 0xFFA0000C, DMAOR = 0xFFA00040,                                  // of channel 0; + 0x10 for the next one
    FRQCR = 0xFFC00000, STBCR = 0xFFC00004, WTCNT = 0xFFC00008, WTCSR = 0xFFC0000C, RCR2 = 0xFFC8003C, ICR = 0xFFD00000, IPRA = 0xFFD00004, IPRB = 0xFFD00008, IPRC = 0xFFD0000C,
    TSTR = 0xFFD80004, TCOR = 0xFFD80008, TCNT = 0xFFD8000C, TCR = 0xFFD80010,                                                      // of timer 0; + 0xC for the next one
    SCSSR1 = 0xFFE00010, SCSMR2 = 0xFFE80000, SCBRR2 = 0xFFE80004, SCSCR2 = 0xFFE80008, SCFTDR2 = 0xFFE8000C, SCFSR2 = 0xFFE80010, SCFRDR2 = 0xFFE80014, SCFCR2 = 0xFFE80018, SCFDR2 = 0xFFE8001C,
    SCSPTR2 = 0xFFE80020, SCLSR2 = 0xFFE80024,
};

// 16 MiB of memory at their physical address, and lines that go to the interrupt controller, as Machine::raise sends them.
class ChipBus final : public TestBus {
public:
    ChipBus() : TestBus(kRamBytes, kMemory) { clock().follow(&now_, &deadline_); }
    sh::InterruptController* controller = nullptr;

    void raise(unsigned line) override {
        TestBus::raise(line);
        if (!controller) return;
        controller->raise(line);
        clock().attention();
    }
    void lower(unsigned line) override {
        TestBus::lower(line);
        if (controller) controller->lower(line);
    }
    // Whether somebody has asked since the last question that the running code comes back at once (Clock::attention).
    bool wanted_attention() {
        const bool yes = deadline_ == 0;
        deadline_ = UINT64_MAX;
        return yes;
    }

private:
    uint64_t now_ = 0, deadline_ = UINT64_MAX;
};

// In Holly's place: asks for what the test says.
class OtherPart final : public system::InterruptPart {
public:
    sh::Interrupt waiting;
    std::vector<unsigned> raised, lowered, taken;
    void raise(unsigned line) override { raised.push_back(line); }
    void lower(unsigned line) override { lowered.push_back(line); }
    sh::Interrupt pending() override { return waiting; }
    void accepted(const sh::Interrupt& interrupt) override { taken.push_back(interrupt.source); }
};

struct Rig {
    explicit Rig(const system::OnChipSettings& settings = {}) : chip(bus, settings), interrupts(holly, chip) { bus.controller = &interrupts; }
    ChipBus bus;
    OtherPart holly;
    system::OnChip chip;
    system::Interrupts interrupts;

    uint32_t get(uint32_t address, unsigned bytes) { return uint32_t(chip.read(address, bytes)); }
    void set(uint32_t address, uint32_t value, unsigned bytes) { chip.write(address, value, bytes); }
    uint32_t get8(uint32_t a) { return get(a, 1); }
    uint32_t get16(uint32_t a) { return get(a, 2); }
    uint32_t get32(uint32_t a) { return get(a, 4); }
    void set8(uint32_t a, uint32_t v) { set(a, v, 1); }
    void set16(uint32_t a, uint32_t v) { set(a, v, 2); }
    void set32(uint32_t a, uint32_t v) { set(a, v, 4); }

    uint64_t now() { return bus.now(); }
    // Time as the running code spends it, without anything that is due being run: what a program sees between two checkpoints.
    void spend(uint64_t cycles) { bus.clock().spend(cycles); }
    void advance(uint64_t cycles) { bus.advance(cycles); }
    uint64_t next() { return bus.clock().next(); }
    bool nothing_armed() { return next() == UINT64_MAX; }
    sh::Interrupt pending() { return interrupts.pending(0); }
    bool up(unsigned line) const { return bus.lines.count(line) != 0; }
};

// What this module writes to the log while this lives.
class LogOfChip {
public:
    LogOfChip() {
        nue_log_sink_desc d;
        NUE_STRUCT_INIT(&d);
        d.kind = NUE_LOG_SINK_CALLBACK;
        d.min_level = NUE_LOG_INFO;
        d.callback = &LogOfChip::line;
        d.userdata = this;
        nue_log_add_sink(&d, &id_);
    }
    ~LogOfChip() { nue_log_remove_sink(id_); }
    LogOfChip(const LogOfChip&) = delete;
    LogOfChip& operator=(const LogOfChip&) = delete;

    std::vector<std::string> lines;
    unsigned with(const char* text) const {
        unsigned n = 0;
        for (const std::string& line : lines) n += line.find(text) != std::string::npos;
        return n;
    }

private:
    static void NUE_CALL line(void* self, const nue_log_record* r) { if (std::strcmp(r->tag, "dreamcast.system") == 0) static_cast<LogOfChip*>(self)->lines.emplace_back(r->message); }
    nue_log_sink_id id_ = 0;
};

}  // namespace nue::legacy::dreamcast::test
