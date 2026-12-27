// A machine for translated guests: memory, a clock, interrupt lines, devices that a test makes up. What a console's bridge does, as short as it can be. Included after the <name>.h of a guest, which says which processor
// and which memory.
#pragma once

#include "nue_legacy/machine/clock.hpp"
#include "nue_legacy/sh/abi.hpp"
#include "nue_legacy/sh/catalogue.hpp"
#include "nue_legacy/sh/program.hpp"
#include "nue_test.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::sh::test {

struct PipelineEnv { using Memory = SH_MEMORY; static constexpr Profile profile = SH_PROFILE; static constexpr Convention convention = Convention::hitachi; };

class PipelineHost final : public Host {
public:
    using M = SH_MEMORY;
    static constexpr Profile P = SH_PROFILE;

    explicit PipelineHost(std::vector<uint8_t>& memory)
        : catalogue(table, [&memory](uint32_t address, uint32_t bytes) { const uint32_t at = M::offset(address); return uint64_t(at) + bytes <= memory.size() ? memory.data() + at : nullptr; }), memory_(memory) {}

    FunctionTable table{M::code_mask};
    CodeCatalogue catalogue;
    machine::Clock clock;
    // Interrupts that wait. On the SH-4, which has one handler for all of them at VBR + 0x600, `source` is the address of the handler that the test wants, and VBR is moved so that it is there.
    std::vector<Interrupt> lines;
    unsigned checkpoints = 0, taken = 0, sleeps = 0, calls_to_nowhere = 0;
    uint32_t stopped_at = 0;                                       // the instruction that was not translated
    std::string stopped_why;
    std::vector<std::pair<uint32_t, CacheOp>> cached;
    std::vector<uint32_t> sent;                                    // store queues
    std::function<void()> when_sent;
    std::function<uint64_t(uint32_t address, unsigned bytes)> device_read;
    std::function<void(uint32_t address, uint64_t value, unsigned bytes)> device_write;

    void run(Context& ctx, uint8_t* base, uint32_t until) override { table.run(ctx, base, until); }
    void missing(Context& ctx, uint8_t* base) override {
        if (table.enter(ctx, base)) return;
        ++calls_to_nowhere;
        ctx.pc = ctx.pr;
    }
    void checkpoint(Context& ctx, uint8_t* base) override {
        ++checkpoints;
        for (;;) {
            clock.service();
            const auto first = std::max_element(lines.begin(), lines.end(), [](const Interrupt& a, const Interrupt& b) { return a.level < b.level; });
            if (first == lines.end() || !accepts<P>(ctx, *first)) return;
            const Interrupt i = *first;
            lines.erase(first);
            const uint32_t back = ctx.pc;
            if (P == Profile::sh4) ctx.vbr = i.source - kVectorInterrupt;
            enter_interrupt<P, M>(ctx, base, i);
            ++taken;
            enter_guest(ctx);
            table.once(ctx, base);
            leave_guest(ctx);
            if (ctx.pc != back) return;
        }
    }
    void sleep(Context& ctx, uint8_t* base) override { ++sleeps; clock.skip(); checkpoint(ctx, base); }
    void trapa(Context& ctx, uint8_t* base, uint32_t, unsigned number) override { enter_trap<P, M>(ctx, base, number); }
    void prefetch(Context&, uint8_t*, uint32_t address) override { sent.push_back(address); if (when_sent) when_sent(); }
    void cache(Context&, uint32_t address, CacheOp op) override { cached.emplace_back(address, op); }
    void unimplemented(Context& ctx, uint32_t pc, const char* what) override { stopped_at = pc; stopped_why = what; park(ctx); }

    uint64_t read(Context&, uint32_t address, unsigned bytes) override {
        if (!M::direct(address - 0x20000000u)) return device_read ? device_read(address, bytes) : 0;
        const uint8_t* p = memory_.data() + M::offset(address - 0x20000000u);                                    // past the cache
        return bytes == 1 ? *p : bytes == 2 ? load_guest<uint16_t, M::big_endian>(p) : load_guest<uint32_t, M::big_endian>(p);
    }
    void write(Context&, uint32_t address, uint64_t value, unsigned bytes) override {
        if (!M::direct(address - 0x20000000u)) { if (device_write) device_write(address, value, bytes); return; }
        uint8_t* p = memory_.data() + M::offset(address - 0x20000000u);
        if (bytes == 1) *p = uint8_t(value);
        else if (bytes == 2) store_guest<uint16_t, M::big_endian>(p, uint16_t(value));
        else store_guest<uint32_t, M::big_endian>(p, uint32_t(value));
    }

private:
    std::vector<uint8_t>& memory_;
};

// One processor with its memory, and the program of a guest in it.
struct PipelineMachine {
    using M = SH_MEMORY;
    static constexpr Profile P = SH_PROFILE;

    std::vector<uint8_t> memory;
    Program program;
    PipelineHost host{memory};
    Context ctx;

    PipelineMachine(const char* file, const CodeModule& module, size_t bytes, uint32_t stack) : memory(bytes) {
        std::string error;
        if (!Program::load_file(file, &program, &error)) { std::printf("  %s\n", error.c_str()); std::exit(1); }
        for (const ProgramSection& s : program.sections) if (s.resident) place(s);
        host.table.attach(ctx);
        ctx.host = &host;
        ctx.sr = 0;                                                // every interrupt can come
        ctx.r[15] = stack;
        host.clock.follow(&ctx.cycles, &ctx.yield_at);
        host.clock.service();
        host.catalogue.add(module);
    }
    PipelineMachine(const PipelineMachine&) = delete;
    PipelineMachine& operator=(const PipelineMachine&) = delete;

    uint8_t* base() { return memory.data(); }
    void place(const ProgramSection& s) { std::copy(s.bytes.begin(), s.bytes.end(), memory.begin() + M::offset(s.address)); }
    const ProgramSection& section(const std::string& name) const {
        for (const ProgramSection& s : program.sections) if (s.name == name) return s;
        std::printf("  the guest has no section %s\n", name.c_str());
        std::exit(1);
    }
    // The address of a function, by the name that the maker gave it.
    uint32_t at(const std::string& name) const {
        for (const ProgramFunction& f : program.functions) if (f.name == name) return f.address;
        std::printf("  the guest has no function %s\n", name.c_str());
        std::exit(1);
    }
    uint32_t word(uint32_t address) const { return load_memory<M, uint32_t>(memory.data(), address); }
    void word(uint32_t address, uint32_t v) { store_memory<M, uint32_t>(memory.data(), address, v); }

    template <class R = uint32_t, class... A> R call(const std::string& name, A... a) { return call_guest<PipelineEnv, R>(ctx, base(), at(name), a...); }
};

}  // namespace nue::legacy::sh::test
