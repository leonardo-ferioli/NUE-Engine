// The recompiled guest of make_guest.cpp, and the chip that some of its code talks to.
#pragma once
#include "layout.hpp"
#include "legacy/x86/guest_host.hpp"
#include "values.hpp"

namespace simd_test {

// Sixty-four registers of 32 bits from kChip on. It writes down how it was asked.
struct Chip final : Machine {
    std::vector<uint32_t> registers = std::vector<uint32_t>(64);
    int words_read = 0, words_written = 0, bytes_written = 0, other = 0;

    uint32_t read(X86Context&, uint32_t address, uint32_t bytes) override {
        ++(bytes == 4 && address % 4 == 0 ? words_read : other);
        return registers[(address - simd_guest::kChip) / 4 % 64];
    }
    void write(X86Context&, uint32_t address, uint32_t bytes, uint32_t v) override {
        uint32_t& r = registers[(address - simd_guest::kChip) / 4 % 64];
        const uint32_t shift = address % 4 * 8;
        if (bytes == 4 && !shift) { ++words_written; r = v; }
        else if (bytes == 1) { ++bytes_written; r = (r & ~(0xFFu << shift)) | (v & 0xFF) << shift; }
        else ++other;
    }
};

struct Run {
    x86_test::GuestHost guest;
    Chip chip;

    template <class T> T get(uint32_t address) const { return x86_ram_load<T>(guest.memory->base(), address); }
    template <class T> void put(uint32_t address, T v) { x86_ram_store<T>(guest.memory->base(), address, v); }
    // The registers that a function must give back, and the state of the x87 unit: every one of these functions leaves it empty, but for a float it returns.
    uint32_t call(const std::string& name, std::initializer_list<uint32_t> arguments, int results = 0) {
        X86Context& c = guest.ctx;
        c.ebx.u32 = 0xB0B0B0B3; c.ebp.u32 = 0xB0B0B0B5; c.esi.u32 = 0xB0B0B0B6; c.edi.u32 = 0xB0B0B0B7;
        const uint32_t esp = c.esp.u32, eax = guest.call(name, arguments);
        const bool kept = c.esp.u32 == esp && c.ebx.u32 == 0xB0B0B0B3 && c.ebp.u32 == 0xB0B0B0B5 && c.esi.u32 == 0xB0B0B0B6 && c.edi.u32 == 0xB0B0B0B7 && c.fmmx == 0
                          && __builtin_popcount(c.fempty) == 8 - results;
        if (!kept) std::printf("  %s: esp %d bytes off, or a register, or the x87 unit (empty %02x, mmx %d)\n", name.c_str(), int(c.esp.u32 - esp), unsigned(c.fempty), int(c.fmmx));
        CHECK(kept);
        return eax;
    }
    double call_float(const std::string& name, std::initializer_list<uint32_t> arguments) {
        call(name, arguments, 1);
        const double v = x87_get(guest.ctx, 0);
        x87_pop(guest.ctx);
        return v;
    }
};

void run_instructions(Run& r);
void run_programs(Run& r);

}  // namespace simd_test
