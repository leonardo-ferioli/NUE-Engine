// The smallest machine that a recompiled guest runs in: a megabyte of memory, the function table, the clock, and a host that writes down what reaches it. The tests of the whole path (assembler, nue_mips_recomp,
// the compiler, this) use it: make_pipeline_*.cpp makes a guest, test_pipeline_*.cpp calls its functions by name.
#pragma once

#include "nue_legacy/mips/abi.hpp"
#include "nue_legacy/mips/clock.hpp"
#include "nue_legacy/mips/function_table.hpp"
#include "nue_legacy/mips/program.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

template <class Environment> class PipelineMachine final : public Host<typename Environment::Context> {
public:
    using Context = typename Environment::Context;
    using Memory = typename Environment::Memory;
    static constexpr uint32_t kBytes = 1u << 20, kStack = 0x000F0000, kData = 0x000E0000;       // physical: the stack grows down from kStack; kData is free for a test

    // Every section of the module whose key is 0 is put where it was linked; the others are overlays, and wait for load().
    PipelineMachine(const std::string& file, const CodeModule<Context>& module) : module(module), memory_(kBytes) {
        std::string error;
        if (!Program::load_file(file, &program, &error)) die("cannot read the guest: " + error);
        bind_imports(module, &unbound, [](const ImportStub& i) -> Function<Context>* { return resolve ? resolve(i) : nullptr; });
        table.attach(ctx);
        ctx.host = this;
        ctx.slice = &clock.slice();
        where_.assign(program.sections.size(), kNowhere);
        for (uint32_t k = 0; k < module.section_count; ++k) if (!module.sections[k].key) load(module.sections[k], module.sections[k].address);
        set32(ctx.r[29], address_of_data(kStack));
    }

    // Before the machine is made: who answers the guest's imports.
    static inline Function<Context>* (*resolve)(const ImportStub&) = nullptr;

    const CodeModule<Context>& module;
    Program program;
    Context ctx;
    FunctionTable<Context> table{Memory::code_mask};
    Clock clock;

    uint8_t* base() { return memory_.data(); }
    // Of the bytes that the test prepares or looks at: the guest's own view of physical memory (its code runs in the same one).
    uint32_t address_of_data(uint32_t physical) const { return (module.sections[0].address & ~Memory::fold(0xFFFFFFFFu)) | physical; }
    template <class T> T read(uint32_t address) { return load_memory<Memory, T>(base(), address); }
    template <class T> void write(uint32_t address, T v) { store_memory<Memory, T>(base(), address, v); }

    const ProgramSection& bytes_of(const CodeSection<Context>& section) const {
        for (const ProgramSection& s : program.sections) if (s.name == section.name) return s;
        die(std::string("the guest has no section ") + section.name);
    }
    void load(const CodeSection<Context>& section, uint32_t address) {
        const ProgramSection& from = bytes_of(section);
        std::memcpy(base() + Memory::fold(address), from.bytes.data(), from.bytes.size());
        where_[size_t(&from - program.sections.data())] = address;
        table.add(section, address);
    }
    // What a loader does after it has put sections that can be anywhere in their places: the addresses inside the code and the data become the ones of now.
    void relocate() {
        for (const ProgramRelocation& r : program.relocations) {
            if (!program.sections[r.target_section].relocatable || where_[r.section] == kNowhere) continue;
            const uint32_t at = where_[r.section] + r.offset, value = where_[r.target_section] + r.target_offset;
            uint32_t w = read<uint32_t>(at);
            switch (r.type) {
            case RelocationType::abs32: w = value; break;
            case RelocationType::jump26: w = (w & 0xFC000000u) | (value >> 2 & 0x03FFFFFFu); break;
            case RelocationType::high16: w = (w & 0xFFFF0000u) | (value + 0x8000u) >> 16; break;
            case RelocationType::low16: w = (w & 0xFFFF0000u) | (value & 0xFFFFu); break;
            default: die("a relocation that this machine does not know");
            }
            write<uint32_t>(at, w);
        }
    }
    const CodeSection<Context>& section(const char* name) const {
        for (uint32_t k = 0; k < module.section_count; ++k) if (!std::strcmp(module.sections[k].name, name)) return module.sections[k];
        die(std::string("the module has no section ") + name);
    }

    // The address of a function by its symbol: where it is now, or was linked when its section is not in memory.
    uint32_t operator[](const char* name) const {
        for (const ProgramSymbol& s : program.symbols) if (s.name == name) return (where_[s.section] == kNowhere ? program.sections[s.section].address : where_[s.section]) + s.offset;
        die(std::string("the guest has no function ") + name);
    }
    template <class R = uint32_t, class... A> R call(const char* name, A... arguments) { return call_guest<Environment, R>(ctx, base(), (*this)[name], arguments...); }
    template <class R = uint32_t, class... A> R call_at(uint32_t address, A... arguments) { return call_guest<Environment, R>(ctx, base(), address, arguments...); }

    // ---- what reached the host. `next` is ctx.pc at that moment: where the guest goes on
    struct Event { uint32_t pc, code, next; };
    std::vector<Event> syscalls, breaks, overflows, traps, coprocessor;
    struct Access { uint32_t address; uint64_t value; unsigned bytes; bool write; };
    std::vector<Access> devices;
    uint64_t device_value = 0;                                           // what a device register reads as
    struct Move { unsigned reg; uint64_t value; };
    std::vector<Move> cop0_writes;
    uint64_t cop0_registers[33] = {};
    std::vector<uint32_t> cop2_commands;
    std::vector<std::string> untranslated;
    unsigned checkpoints = 0, calls_to_nowhere = 0;
    std::function<void(Context&)> at_checkpoint, at_syscall;

    void run(Context& c, uint8_t* b, uint32_t until) override { table.run(c, b, until); }
    void missing(Context& c, uint8_t* b) override {
        if (table.enter(c, b)) return;
        if (++calls_to_nowhere > 100) die("the guest is lost");          // rather than for ever
        c.pc = lo32(c.r[31]);
    }
    void checkpoint(Context& c, uint8_t*) override {
        ++checkpoints;
        clock.service();
        if (at_checkpoint) at_checkpoint(c);
    }
    void syscall(Context& c, uint8_t*, uint32_t pc, uint32_t code) override { syscalls.push_back({pc, code, c.pc}); if (at_syscall) at_syscall(c); }
    void breakpoint(Context& c, uint8_t*, uint32_t pc, uint32_t code) override { breaks.push_back({pc, code, c.pc}); }
    void trap(Context& c, uint8_t*, uint32_t pc) override { traps.push_back({pc, 0, c.pc}); }
    void overflow(Context& c, uint8_t*, uint32_t pc) override { overflows.push_back({pc, 0, c.pc}); }
    uint64_t cop0_read(Context&, unsigned reg) override { return cop0_registers[reg]; }
    void cop0_write(Context&, unsigned reg, uint64_t value) override { cop0_writes.push_back({reg, value}); cop0_registers[reg] = value; }
    void cop0(Context& c, uint8_t*, uint32_t pc, uint32_t word) override { coprocessor.push_back({pc, word, c.pc}); }
    uint64_t cop2(Context&, uint8_t*, uint32_t, typename Host<Context>::Cop2, uint32_t, uint64_t value) override { cop2_commands.push_back(uint32_t(value)); return 0; }
    uint64_t device_read(Context&, uint32_t address, unsigned bytes) override { devices.push_back({address, 0, bytes, false}); return device_value; }
    void device_write(Context&, uint32_t address, uint64_t value, unsigned bytes) override { devices.push_back({address, value, bytes, true}); }
    void unimplemented(Context&, uint32_t, const char* what) override { untranslated.push_back(what); }

private:
    [[noreturn]] static void die(const std::string& text) { std::printf("%s\n", text.c_str()); std::exit(1); }
    static void unbound(Context& c, uint8_t*) { std::printf("call to an import that nobody provides, at %08X\n", c.pc); std::exit(1); }
    static constexpr uint32_t kNowhere = 0xFFFFFFFF;
    std::vector<uint8_t> memory_;
    std::vector<uint32_t> where_;                                        // by the sections of the program
};

}  // namespace nue::legacy::mips::test
