// A dol::Guest with a bus, a clock and memory, and no processor: what the parts of a console need when they are put together.
#pragma once
#include "nue_legacy/dol/bridge/guest.hpp"
#include "nue_legacy/dol/bridge/testing.hpp"

#include <cstdio>
#include <cstdlib>

struct FakeGuest final : nue::legacy::dol::Guest {
    nue::legacy::dol::TestMachine console;

    nue::legacy::dol::Bus& bus() override { return console.bus; }
    nue::legacy::dol::Clock& clock() override { return console.clock; }
    nue::legacy::dol::InterruptLines& interrupts() override { return console.interrupts; }
    nue::legacy::dol::Memory& memory() override { return console.memory; }
    uint32_t interrupt_cause() const override { return console.interrupts.cause; }

    // The rest belongs to a guest that runs.
    [[noreturn]] static void none() { std::printf("  FAIL the module asked for a processor\n"); std::exit(1); }
    nue::legacy::ppc::PPCContext750& context() override { none(); }
    uint8_t* base() override { none(); }
    nue::legacy::ArenaMemory& arena() override { none(); }
    nue::legacy::ppc::PPCFunctionTable& functions() override { none(); }
    void set_pipe(nue::legacy::dol::PipeTarget*) override { none(); }
    void set_interrupt_mask(uint32_t) override { none(); }
    void add_module(const nue::legacy::ppc::PPCModule&) override { none(); }
    void add_relocatable(const nue::legacy::ppc::PPCModule&, uint32_t, std::span<const uint32_t>, uint32_t) override { none(); }
    void replace(uint32_t, nue::legacy::ppc::PPCFunction750*) override { none(); }
    bool bind_symbols(std::span<const Name>, std::string*) override { none(); }
    void start(uint32_t) override { none(); }
    void stop() override { none(); }
    void wait() override { none(); }
    bool in_interrupt() const override { none(); }
};
