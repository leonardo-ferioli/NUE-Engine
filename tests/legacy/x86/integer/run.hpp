// The recompiled guest, and the machine around it: it writes down what the guest asks of it.
#pragma once
#include "legacy/x86/guest_host.hpp"
#include "nue_test.h"

#include <cstring>
#include <string>
#include <vector>

namespace integer_test {
using namespace x86_test;

struct Recorder final : Machine {
    std::string heard;                                          // "+" and "-": the interrupt flag; the rest by its name
    std::string privileges;                                     // the texts, each with a ; behind it
    std::vector<uint32_t> hardware = std::vector<uint32_t>(64); // from 0xFD000000 on
    std::vector<uint32_t> accesses;                             // address, bytes
    uint32_t in_port = 0, out_port = 0, out_value = 0, port_value = 0;
    uint32_t vector = 0, raised = 0, raised_at = 0, turns = 0, writes_at_turn = 0, turn_value = 0;

    uint32_t read(X86Context&, uint32_t address, uint32_t bytes) override {
        accesses.push_back(address);
        accesses.push_back(bytes);
        const uint32_t v = hardware[(address - 0xFD000000) / 4 % 64] >> (address % 4 * 8);
        return bytes == 4 ? v : v & ((1u << (bytes * 8)) - 1);
    }
    void write(X86Context&, uint32_t address, uint32_t bytes, uint32_t v) override {
        accesses.push_back(address);
        accesses.push_back(bytes);
        const uint32_t shift = address % 4 * 8, mask = (bytes == 4 ? 0xFFFFFFFFu : (1u << (bytes * 8)) - 1) << shift;
        uint32_t& word = hardware[(address - 0xFD000000) / 4 % 64];
        word = (word & ~mask) | ((v << shift) & mask);
    }
    uint32_t port_in(X86Context&, uint32_t port, uint32_t) override { in_port = port; return port_value; }
    void port_out(X86Context&, uint32_t port, uint32_t bytes, uint32_t v) override { out_port = port; out_value = v; heard += std::to_string(bytes); }
    void interrupts(X86Context& ctx, bool enabled) override { heard += ((ctx.eflags & X86_IF) != 0) == enabled ? (enabled ? "+" : "-") : "?"; }
    void privileged(X86Context& ctx, uint32_t, const char* text) override {
        privileges += text;
        privileges += ';';
        if (std::strcmp(text, "rdmsr") == 0) ctx.eax.u32 = ctx.ecx.u32 + 1;
    }
    void interrupt(X86Context&, uint32_t, uint32_t v) override { vector = v; heard += '!'; }
    void raise(X86Context&, uint32_t address, uint32_t status) override { raised = status; raised_at = address; }
    void safepoint(X86Context& ctx) override {
        ++turns;
        if (turns == writes_at_turn) x86_ram_store<uint32_t>(ctx.base, turn_value, 0x55);
        if (turns >= writes_at_turn) ctx.pending.store(0);
    }
};

struct Run {
    GuestHost guest;
    Recorder machine;
    X86Context& ctx() { return guest.ctx; }
    uint8_t* memory(uint32_t address) { return guest.memory->base() + address; }
    // A cdecl call. The callee's registers come back, and esp stands at the first argument.
    uint32_t call(const std::string& name, std::initializer_list<uint32_t> arguments = {}) {
        const auto place = guest.labels.find(name);
        if (place == guest.labels.end()) { std::printf("  no function %s in the guest\n", name.c_str()); CHECK(false); return 0; }
        X86Context& c = ctx();
        const uint32_t esp = c.esp.u32;
        const std::vector<uint32_t> v(arguments);
        for (size_t n = v.size(); n-- > 0;) x86_push32(c, c.base, v[n]);
        const uint32_t first = c.esp.u32;
        x86_push32(c, c.base, kReturnToHost);
        c.ebx.u32 = 0xB0B0B0B3; c.ebp.u32 = 0xB0B0B0B5; c.esi.u32 = 0xB0B0B0B6; c.edi.u32 = 0xB0B0B0B7;
        x86_call(c, c.base, place->second);
        const bool kept = c.esp.u32 == first && c.ebx.u32 == 0xB0B0B0B3 && c.ebp.u32 == 0xB0B0B0B5 && c.esi.u32 == 0xB0B0B0B6 && c.edi.u32 == 0xB0B0B0B7;
        if (!kept) std::printf("  %s: esp %d bytes off, ebx %08X ebp %08X esi %08X edi %08X\n", name.c_str(), int(c.esp.u32 - first), unsigned(c.ebx.u32), unsigned(c.ebp.u32), unsigned(c.esi.u32), unsigned(c.edi.u32));
        CHECK(kept);
        c.esp.u32 = esp;
        return c.eax.u32;
    }
    // The address where the guest stopped for good, 0 when it returned.
    uint32_t stops(const std::string& name, std::initializer_list<uint32_t> arguments = {}) {
        const uint32_t esp = ctx().esp.u32;
        uint32_t address = 0;
        try { call(name, arguments); } catch (const GuestFault& e) { address = e.address; }
        ctx().esp.u32 = esp;
        return address;
    }
};
inline constexpr uint32_t kData = 0x20000;

void run_flags(Run& r);
void run_conditions(Run& r);
void run_partial(Run& r);
void run_muldiv(Run& r);
void run_shifts(Run& r);
void run_bits(Run& r);
void run_strings(Run& r);
void run_stack_games(Run& r);
void run_switch(Run& r);
void run_atomic(Run& r);
void run_system(Run& r);

// Values where an instruction goes wrong.
inline constexpr uint32_t kCorners[] = {0, 1, 2, 9, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x12345678, 0x7FFFFFFF, 0x80000000, 0xA5A5A5A5, 0xFFFFFFFE, 0xFFFFFFFF};
}  // namespace integer_test
