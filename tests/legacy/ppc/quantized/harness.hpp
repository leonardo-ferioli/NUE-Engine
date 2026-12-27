// A thread of the guest, memory for it, and a bridge that writes down what it is asked. The generated header comes first.
#pragma once
#include "guest.h"
#include "nue_legacy/ppc/guest.hpp"
#include "nue_test.h"
#include "quantized/model.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace nue::legacy::ppc::test {

struct Asked { bool store; uint32_t address; uint64_t value; uint32_t bytes; };

struct Machine {
    static constexpr uint32_t kBytes = 0x4000;                          // guest addresses from 0
    Program program;
    PPCFunctionTable table{ppc_miss(static_cast<const PPCContext*>(nullptr))};
    PPCHooks<PPCContext> hooks = PPCHooks<PPCContext>::defaults();
    PPCContext ctx;
    PPCPipe pipe;
    std::vector<uint8_t> memory = std::vector<uint8_t>(kBytes);

    static std::vector<Asked>& asked() { static std::vector<Asked> list; return list; }
    static uint64_t& answer() { static uint64_t v; return v; }          // what the bridge gives for a load
    static std::string& sent() { static std::string s; return s; }      // what left the pipe

    bool open(int argc, char** argv) {
        std::string error;
        if (argc != 2 || !load(std::filesystem::path(argv[1]) / "program", program, &error)) return std::fprintf(stderr, "%s\n", error.c_str()), false;
        ppc_add_module(table, guest_module);
        hooks.load = [](PPCContext&, uint8_t*, uint32_t a, uint32_t n) { asked().push_back({false, a, 0, n}); return answer(); };
        hooks.store = [](PPCContext&, uint8_t*, uint32_t a, uint64_t v, uint32_t n) { asked().push_back({true, a, v, n}); };
        hooks.pipe_full = [](PPCContext& c, uint8_t*) {
            CHECK(c.pipe->count >= 32 && c.pipe->count <= sizeof c.pipe->bytes);
            sent().append(reinterpret_cast<const char*>(c.pipe->bytes), 32);
            c.pipe->count -= 32;
            std::memmove(c.pipe->bytes, c.pipe->bytes + 32, c.pipe->count);
        };
        ppc_clear(ctx, table, hooks);
        ctx.pipe = &pipe;
        return guest_module.code_hash == code_hash(program);
    }
    uint32_t at(const std::string& name) const {
        for (const FunctionSeed& f : program.functions) if (f.name == name) return f.address;
        std::printf("  the guest has no function %s\n", name.c_str());
        CHECK(false);
        return 0;
    }
    void call(uint32_t address) { asked().clear(); ppc_call(ctx, memory.data(), address); }
    void call(const std::string& name) { call(at(name)); }

    void put(uint32_t address, uint32_t bytes, uint32_t v) { for (uint32_t k = 0; k < bytes; ++k) memory[address + k] = uint8_t(v >> 8 * (bytes - 1 - k)); }
    uint32_t get(uint32_t address, uint32_t bytes) const { uint32_t v = 0; for (uint32_t k = 0; k < bytes; ++k) v = v << 8 | memory[address + k]; return v; }
    void set_pair(int n, uint64_t first, uint64_t second) { ctx.f[n].u64 = first; ctx.f[n].ps1_u64 = second; }
};
inline Machine& machine() { static Machine m; return m; }
inline void rest_mode() { ppc_write_fpscr(machine().ctx, 0, ~0u); }

// A check that says what it was about, and falls silent after a while.
inline void expect(bool good, const char* what, const std::string& where, uint64_t found, uint64_t wanted) {
    ++nue_test::checks();
    if (good) return;
    ++nue_test::failures();
    static int shown;
    if (++shown <= 60) std::printf("  FAIL %s, %s: %llx, not %llx\n", where.c_str(), what, (unsigned long long)found, (unsigned long long)wanted);
}
inline uint64_t noise() { static uint64_t s = 0x9E3779B97F4A7C15ull; s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }

void every_load();                                                      // values.cpp
void every_store();
void known_results();                                                   // known.cpp
void every_address();                                                   // places.cpp
void a_register_the_guest_writes();
void what_the_bridge_sees();
void the_pipe();

}  // namespace nue::legacy::ppc::test
