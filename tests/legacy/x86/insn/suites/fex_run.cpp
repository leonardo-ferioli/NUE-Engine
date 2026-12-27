// Runs FEX's 32-bit programs, recompiled, and compares the registers with what each source says. A program ends at its hlt.
#include "fex.hpp"

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/x86/x87.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace nue::legacy::x86;

struct Over {};
struct Host : Machine {
    std::string why;
    [[noreturn]] void trap(X86Context&, uint32_t address, const char* text) override {
        why = std::strcmp(text, "hlt") ? GuestFault(address, text).what() : "";
        throw Over{};
    }
    void privileged(X86Context&, uint32_t, const char*) override {}
};

double value_of(uint64_t lo, uint32_t hi, const FunctionTable& functions, Machine& machine) {
    X86Context c;
    x86_init(c, nullptr, functions, machine);
    x87_fld_f80(c, lo, uint16_t(hi));
    return x87_get(c, 0);
}

// The text of what differs; empty when nothing does.
std::string check(const FexTest& t, const X86Context& c, const FunctionTable& functions, Machine& machine) {
    uint8_t image[kFxsaveBytes];
    x87_fxsave(c, image);
    char text[200];
    for (int k = 0; k < t.value_count; ++k) {
        const FexValue& v = t.values[k];
        if (v.kind == 'r') {
            if (c.r[v.n].u32 == uint32_t(v.lo)) continue;
            std::snprintf(text, sizeof(text), "register %d is %08x and not %08x", v.n, unsigned(c.r[v.n].u32), unsigned(v.lo));
            return text;
        }
        if (v.kind == 'x') {
            if (c.xmm[v.n].q[0] == v.lo && (!v.whole || c.xmm[v.n].q[1] == v.hi)) continue;
            std::snprintf(text, sizeof(text), "xmm%d is %016llx %016llx and not %016llx %016llx", v.n, static_cast<unsigned long long>(c.xmm[v.n].q[0]), static_cast<unsigned long long>(c.xmm[v.n].q[1]),
                          static_cast<unsigned long long>(v.lo), static_cast<unsigned long long>(v.hi));
            return text;
        }
        const uint8_t* const at = image + 0x20 + 16 * ((unsigned(v.n) - c.ftop) & 7);
        uint64_t lo;
        uint16_t hi;
        std::memcpy(&lo, at, 8);
        std::memcpy(&hi, at + 8, 2);
        if (lo == v.lo && (!v.whole || hi == v.hi)) continue;
        // These programs work with 64 bits of precision, and the model with 53.
        const double a = value_of(lo, hi, functions, machine), b = value_of(v.lo, uint32_t(v.hi), functions, machine);
        if (v.whole && (a == b || (std::isnan(a) && std::isnan(b)) || ((v.lo & 0x7FF) && std::fabs(a - b) <= std::fabs(b) * 0x1p-52))) continue;
        std::snprintf(text, sizeof(text), "x87 register %d is %04x:%016llx (%.17g) and not %04x:%016llx (%.17g)", v.n, hi, static_cast<unsigned long long>(lo), a, unsigned(v.hi), static_cast<unsigned long long>(v.lo), b);
        return text;
    }
    return {};
}

std::string run(const FexTest& t, const std::string& folder) {
    std::unique_ptr<nue::legacy::ArenaMemory> memory = nue::legacy::ArenaMemory::create();
    std::ifstream in(folder + "/asm/" + std::to_string(t.index) + ".bin", std::ios::binary);
    const std::vector<char> code{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    // The code and room behind it, a stack, and the memory that every program of the suite may use.
    const struct { uint32_t address, bytes; } parts[] = {{0x10000, uint32_t(code.size()) + 0x2000}, {0x00800000, 0x10000}, {0xE0000000, 0x10000}};
    if (!memory) return "no memory";
    for (const auto& p : parts) if (NUE_FAILED(memory->commit(p.address, p.bytes, nue::legacy::kPageReadWrite))) return "no memory";
    for (int n = 0; n < t.memory_count; ++n) {
        const FexMemory& m = t.memory[n];
        if (m.given) std::memcpy(memory->base() + m.address, &m.value, m.bytes < 8 ? m.bytes : 8);
        else if (NUE_FAILED(memory->commit(m.address, m.bytes, nue::legacy::kPageReadWrite))) return "no memory";
    }
    std::memcpy(memory->base() + 0x10000, code.data(), code.size());
    FunctionTable functions;
    Host machine;
    X86Context c;
    x86_add_module(functions, *t.module);
    x86_init(c, memory->base(), functions, machine);
    c.esp.u32 = 0x0080FF00;
    x87_fninit(c);
    try {
        const FunctionTable::Entry* const entry = functions.find(t.module->entry);
        if (!entry) return "no function";
        entry->function(c, memory->base());
        machine.why = "it came back";
    } catch (const Over&) {
    } catch (const std::exception& e) {
        machine.why = e.what();
    }
    const std::string differs = machine.why.empty() ? check(t, c, functions, machine) : machine.why;
    x86_host_float(0x1F80);
    return differs;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    int good = 0, bad = 0, out = 0;
    for (int n = 0; n < kFexTestCount; ++n) {
        const FexTest& t = kFexTests[n];
        if (t.left_out) { ++out; std::printf("  left out: %s: %s\n", t.name, t.left_out); continue; }
        const std::string why = run(t, argv[1]);
        if (why.empty()) { ++good; continue; }
        ++bad;
        std::printf("  FAILED: %s: %s\n", t.name, why.c_str());
    }
    std::printf("FEX 32Bit_ASM: %d programs end as they should, %d do not, %d left out\n", good, bad, out);
    return bad || good < 150 ? 1 : 0;
}
