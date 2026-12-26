// A program that runs recompiled functions with nothing of a console around them: an arena, a stack, a thread block, the labels make_guest wrote.
#pragma once
#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/x86/host_call.hpp"
#include "nue_legacy/x86/module.h"
#include "nue_legacy/x86/program.hpp"

#include <fstream>
#include <map>
#include <memory>

namespace x86_test {
using namespace nue::legacy::x86;

struct GuestHost {
    static constexpr uint32_t kStack = 0x00800000, kStackBytes = 0x00100000, kBlock = 0x00900000;
    std::unique_ptr<nue::legacy::ArenaMemory> memory;
    FunctionTable functions;
    Machine bare;
    Machine* machine = &bare;
    X86Context ctx;
    std::map<std::string, uint32_t> labels;
    uint32_t code_begin = 0, code_end = 0;

    // The program's sections, its functions, and the labels of its test.
    bool open(const std::string& folder, const X86Module& module, Machine* with = nullptr) {
        if (with) machine = with;
        memory = nue::legacy::ArenaMemory::create();
        Program p;
        std::string error;
        if (!memory || !load(folder + "/program", p, &error)) { std::printf("cannot open the guest: %s\n", error.c_str()); return false; }
        for (const Section& s : p.sections) {
            if (NUE_FAILED(memory->commit(s.address, s.size ? s.size : 1, nue::legacy::kPageReadWrite))) return false;
            if (!s.bytes.empty()) std::memcpy(memory->base() + s.address, s.bytes.data(), s.bytes.size());
        }
        if (NUE_FAILED(memory->commit(kStack, kStackBytes, nue::legacy::kPageReadWrite)) || NUE_FAILED(memory->commit(kBlock, 0x1000, nue::legacy::kPageReadWrite))) return false;
        if (module.code_hash != code_hash(p)) { std::printf("the code is of another guest\n"); return false; }
        x86_add_module(functions, module);
        x86_init(ctx, memory->base(), functions, *machine);
        ctx.esp.u32 = kStack + kStackBytes - 64;
        ctx.fs_base = kBlock;
        put(kBlock, 0xFFFFFFFF);
        std::ifstream in(folder + "/labels.txt");
        std::string name;
        for (uint32_t address; in >> std::hex >> address >> name;) labels[name] = address;
        return true;
    }
    uint32_t get(uint32_t address) const { return x86_ram_load<uint32_t>(memory->base(), address); }
    void put(uint32_t address, uint32_t v) { x86_ram_store<uint32_t>(memory->base(), address, v); }
    uint32_t call(const std::string& name, std::initializer_list<uint32_t> arguments = {}) { return call_guest(ctx, labels.at(name), arguments); }
};

}  // namespace x86_test
