// An SH-4 with memory and one device, to run the guests of the floating point tests on. No clock and no interrupts: those have the pipeline tests.
#pragma once

#include "fpu_memory.hpp"
#include "nue_legacy/sh/abi.hpp"
#include "nue_legacy/sh/function_table.hpp"
#include "nue_legacy/sh/program.hpp"
#include "nue_test.h"

#include <algorithm>
#include <string>
#include <vector>

namespace nue::legacy::sh::test {

struct FpuAccess {
    uint32_t address = 0;
    unsigned bytes = 0;
    bool store = false;
    uint64_t value = 0;
    bool operator==(const FpuAccess&) const = default;
};
// What the device answers: a number that only depends on the address.
inline uint64_t fpu_device(uint32_t address, unsigned bytes) {
    const uint64_t v = (uint64_t(address) * 0x9E3779B97F4A7C15ull) ^ 0x3F1234563E654321ull;
    return bytes == 8 ? v : v >> (64 - 8 * bytes);
}

class FpuHost final : public Host {
public:
    FunctionTable table{FpuMemory::code_mask};
    std::vector<FpuAccess> accesses;

    void run(Context& ctx, uint8_t* base, uint32_t until) override { table.run(ctx, base, until); }
    void checkpoint(Context&, uint8_t*) override {}
    void sleep(Context&, uint8_t*) override {}
    uint64_t read(Context&, uint32_t address, unsigned bytes) override {
        const uint64_t v = fpu_device(address, bytes);
        accesses.push_back({address, bytes, false, v});
        return v;
    }
    void write(Context&, uint32_t address, uint64_t value, unsigned bytes) override { accesses.push_back({address, bytes, true, value}); }
};

struct FpuMachine {
    std::vector<uint8_t> memory = std::vector<uint8_t>(kFpuRamBytes);
    Program program;
    FpuHost host;
    Context ctx;

    FpuMachine(const char* file, const CodeModule& module) {
        std::string error;
        if (!Program::load_file(file, &program, &error)) { std::printf("  %s\n", error.c_str()); std::exit(1); }
        for (const ProgramSection& s : program.sections) std::copy(s.bytes.begin(), s.bytes.end(), memory.begin() + FpuMemory::offset(s.address));
        for (uint32_t s = 0; s < module.section_count; ++s) host.table.add(module.sections[s]);
        host.table.attach(ctx);
        ctx.host = &host;
        ctx.r[15] = kFpuStack;
    }
    FpuMachine(const FpuMachine&) = delete;
    FpuMachine& operator=(const FpuMachine&) = delete;

    uint32_t at(const std::string& name) const {
        for (const ProgramFunction& f : program.functions) if (f.name == name) return f.address;
        std::printf("  the guest has no function %s\n", name.c_str());
        std::exit(1);
    }
    uint32_t word(uint32_t address) const { return load_memory<FpuMemory, uint32_t>(memory.data(), address); }
    void word(uint32_t address, uint32_t v) { store_memory<FpuMemory, uint32_t>(memory.data(), address, v); }

    // One function until it returns, with the registers as they are in ctx.
    void run(uint32_t address) {
        ctx.pc = address;
        ctx.pr = kHostReturn;
        enter_guest(ctx);
        host.table.run(ctx, memory.data(), kHostReturn);
        leave_guest(ctx);
    }
    void call(const std::string& name) { run(at(name)); }
};

}  // namespace nue::legacy::sh::test
