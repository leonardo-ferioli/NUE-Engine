// What a guest of these tests needs to run: an arena with the program in it, a stack, the table and one context. The generated header comes first.
#pragma once
#include "nue_legacy/ppc/abi_750.hpp"
#include "nue_legacy/ppc/abi_cell.hpp"
#include "nue_legacy/ppc/guest.hpp"

#include <cstdio>
#include <stdexcept>
#include <string>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kStackLow = 0x80100000, kStackTop = 0x80180000;

struct Stopped { PPCStop why; uint32_t address; std::string what; };

struct Machine {
    Program program;
    std::unique_ptr<ArenaMemory> memory;
    uint8_t* base = nullptr;
    PPCFunctionTable table;
    PPCHooks<PPCContext> hooks = PPCHooks<PPCContext>::defaults();
    PPCContext ctx;

    Machine() : table(ppc_miss(static_cast<const PPCContext*>(nullptr))) {
        hooks.stop = [](PPCContext&, PPCStop why, uint32_t address, const char* what) { throw Stopped{why, address, what ? what : ""}; };
    }
    // The program of this folder, in memory.
    bool open(const std::filesystem::path& folder, const PPCModule& module) {
        std::string error;
        if (!load(folder, program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), false;
        ArenaConfig config;
        config.alloc_begin = 0x20000000;
        config.alloc_end = 0x70000000;
        memory = ArenaMemory::create(config);
        if (!memory || NUE_FAILED(place(*memory, program)) || NUE_FAILED(memory->commit(kStackLow, kStackTop - kStackLow, kPageReadWrite))) return false;
        base = memory->base();
        ppc_add_module(table, module);
        ppc_clear(ctx, table, hooks);
        return module.code_hash == code_hash(program);
    }
    uint32_t at(const std::string& name) const {
        for (const FunctionSeed& f : program.functions) if (f.name == name) return f.address;
        std::fprintf(stderr, "the guest has no function %s\n", name.c_str());
        return 0;
    }
    // Calls an address with whole registers, as neither convention would.
    uint32_t run(uint32_t address, uint64_t r3 = 0, uint64_t r4 = 0, uint64_t r5 = 0, uint64_t r6 = 0) {
        ctx.r1.u64 = kStackTop - 0x100;
        ctx.r3.u64 = r3;
        ctx.r4.u64 = r4;
        ctx.r5.u64 = r5;
        ctx.r6.u64 = r6;
        ctx.lr = 0;
        ppc_call(ctx, base, address);
        return ctx.r3.u32;
    }
    uint32_t run(const std::string& name, uint64_t r3 = 0, uint64_t r4 = 0, uint64_t r5 = 0, uint64_t r6 = 0) { return run(at(name), r3, r4, r5, r6); }
    void host(uint32_t address, PPCFunctionOf<PPCContext>* function) { table.set(address, ppc_any<PPCContext>(function)); }
};

}  // namespace nue::legacy::ppc::test
