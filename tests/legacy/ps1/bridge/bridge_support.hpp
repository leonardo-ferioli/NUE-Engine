// What the bridge's tests share: the smallest kernel that can take an interrupt, a machine with the test's program in it, and a way to go on after the layer stops.
#pragma once

#include "ps1_bridge_main.h"

#include "nue_legacy/mips/program.hpp"
#include "nue_legacy/ps1/bridge/machine.hpp"

#include "nue_test.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace bridge_test {

using namespace nue::legacy;
using ps1::Context;
using ps1::Machine;

inline constexpr uint32_t kData = 0x80020000, kEnabled = ps1::kStatusEnabled | ps1::kStatusLine;

// Saves the registers, pushes the status register, calls the guest's handler on a stack of its own and puts everything back: what the console's kernel does, without its chains of handlers.
class TestKernel final : public ps1::KernelInterface {
public:
    explicit TestKernel(Machine& m) : machine(m) {}
    Machine& machine;
    uint32_t handler = 0;                                                    // a guest function; 0: none, and nobody acknowledges
    bool pops = false;                                                       // `rfe`: by this kernel; false: it leaves that to the machine
    struct Taken { uint32_t pc, status, cause; };
    std::vector<Taken> taken;
    struct Asked { uint32_t pc, code, number, next; };
    std::vector<Asked> syscalls, breaks;
    unsigned returns = 0;

    void interrupt(Context& ctx, uint8_t*) override {
        CHECK(machine.in_exception());
        const Context before = ctx;
        ctx.cop0_epc = ctx.pc;
        ctx.cop0_cause = 0;
        ctx.cop0_status = ps1::status_pushed(ctx.cop0_status);
        taken.push_back({ctx.pc, ctx.cop0_status, uint32_t(machine.cop0_read(ctx, 13))});
        mips::set32(ctx.r[29], 0x8000DF00);
        if (handler) machine.call(handler);
        std::memcpy(ctx.r, before.r, sizeof ctx.r);
        ctx.hi = before.hi;
        ctx.lo = before.lo;
        ctx.pc = ctx.cop0_epc;
        ctx.cop0_status = ps1::status_popped(ctx.cop0_status);
    }
    void syscall(Context& ctx, uint8_t*, uint32_t pc, uint32_t code) override {
        const uint32_t number = mips::lo32(ctx.r[4]);
        syscalls.push_back({pc, code, number, ctx.pc});
        if (number == 1) {
            mips::set32(ctx.r[2], (ctx.cop0_status & kEnabled) == kEnabled);
            ctx.cop0_status &= ~kEnabled;
        } else if (number == 2) {
            ctx.cop0_status |= kEnabled;
        }
    }
    void breakpoint(Context& ctx, uint8_t*, uint32_t pc, uint32_t code) override { breaks.push_back({pc, code, 0, ctx.pc}); }
    void return_from_exception(Context& ctx) override {
        ++returns;
        if (pops) ctx.cop0_status = ps1::status_popped(ctx.cop0_status);
    }
};

inline mips::Program load_program(const char* file) {
    mips::Program p;
    std::string error;
    if (!mips::Program::load_file(file, &p, &error)) { std::printf("cannot read %s: %s\n", file, error.c_str()); std::exit(1); }
    return p;
}
inline std::unique_ptr<Machine> make_machine() {
    std::string error;
    std::unique_ptr<Machine> m = Machine::create(&error);
    if (!m) { std::printf("no machine: %s\n", error.c_str()); std::exit(1); }
    return m;
}

// The machine with the program of make_main.cpp in memory and its handler in place, interrupts on.
struct Console {
    std::unique_ptr<Machine> owner = make_machine();
    Machine& machine = *owner;
    TestKernel kernel{machine};
    mips::Program program = load_program(NUE_GUEST_DIR_ps1_bridge_main "/ps1_bridge_main.nmp");

    Console() {
        put(program.sections[0].address, program.sections[0].bytes);
        machine.add_code(main_module);
        machine.set_kernel(&kernel);
        kernel.handler = (*this)["on_interrupt"];
        machine.context().cop0_status = kEnabled;
    }
    uint32_t operator[](const char* name) const {
        for (const mips::ProgramSymbol& s : program.symbols) if (s.name == name) return program.sections[s.section].address + s.offset;
        std::printf("the guest has no function %s\n", name);
        std::exit(1);
    }
    template <class... A> uint32_t call(const char* name, A... arguments) { return machine.call<uint32_t>((*this)[name], uint32_t(arguments)...); }
    uint32_t word(uint32_t address) { return mips::load_memory<ps1::Memory, uint32_t>(machine.base(), address); }
    void word(uint32_t address, uint32_t v) { mips::store_memory<ps1::Memory, uint32_t>(machine.base(), address, v); }
    void put(uint32_t address, const std::vector<uint8_t>& bytes) { std::memcpy(machine.base() + ps1::Memory::fold(address), bytes.data(), bytes.size()); }
};

// The layer stops with a message where it cannot go on. Only from code of the host: nothing of the guest is left on the way.
struct Stopped { std::string text; };
[[noreturn]] inline void stop_here(const char* text) { throw Stopped{text}; }
template <class F> std::string stops(F&& run) {
    mips::set_fatal_handler(stop_here);
    try { run(); } catch (const Stopped& s) { mips::set_fatal_handler(nullptr); return s.text; }
    mips::set_fatal_handler(nullptr);
    return "";
}
inline void says(const std::string& text, const char* what) {
    if (text.find(what) == std::string::npos) std::printf("  \"%s\" does not say \"%s\"\n", text.c_str(), what);
    CHECK(text.find(what) != std::string::npos);
}

}  // namespace bridge_test
