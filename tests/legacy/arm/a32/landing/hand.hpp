// For functions written by hand as the recompiler writes them: a processor with 1 MiB of memory at 0x00100000, modules without the tool, and how much of the host's stack is in
// use when the guest passes by.
#pragma once
#define A32_ARCH 4
#define A32_MODEL Pages
#include "nue_legacy/arm/a32/code.h"
#include "nue_legacy/arm/stop.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace hand {
using namespace nue::legacy::arm;

inline constexpr uint32_t kRam = 0x00100000, kRamBytes = 0x00100000, kStackTop = kRam + kRamBytes - 0x100;

// From the lowest to the highest place that anybody was at.
struct HostStack {
    uintptr_t low = ~uintptr_t(0), high = 0;
    void look() {
        const auto here = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
        low = std::min(low, here);
        high = std::max(high, here);
    }
    size_t used() const { return high < low ? 0 : size_t(high - low); }
};
inline HostStack g_stack;

template <size_t n> constexpr A32Module module_of(const char* name, const A32Entry (&entries)[n]) {     // `entries` sorted by key
    return {kA32CodeVersion, name, Isa::V4T, 0, -1, 0, entries, uint32_t(n), nullptr, nullptr};
}

struct Machine {
    std::vector<uint8_t> ram = std::vector<uint8_t>(kRamBytes);
    std::vector<uint8_t*> pages = std::vector<uint8_t*>(kA32Pages);
    A32Code code;
    A32Host host = a32_default_host();
    A32Core core;
    A32Context& c = core.c;
    explicit Machine(uint32_t depth = 1u << 16) : core(host, depth) {
        for (uint32_t n = 0; n < kRamBytes / kA32PageBytes; ++n) pages[(kRam >> kA32PageShift) + n] = ram.data() + size_t(n) * kA32PageBytes;
        c.read_pages = c.write_pages = pages.data();
        c.code = &code;
        c.r[13] = kStackTop;
        g_stack = HostStack();
    }
    // A program that the recompiler translated: its bytes into this memory, its functions into the table.
    void load(const Program& program, const A32Module& module) {
        CHECK_EQ(module.code_hash, code_hash(program));
        for (const Segment& s : program.segments) {
            CHECK(s.address >= kRam && s.address + s.bytes.size() <= kRam + kRamBytes);
            std::copy(s.bytes.begin(), s.bytes.end(), ram.begin() + std::ptrdiff_t(s.address - kRam));
        }
        code.attach(module);
    }
    uint32_t word(uint32_t address) const { uint32_t v; std::memcpy(&v, ram.data() + (address - kRam), 4); return v; }
};

// A program out of the folder that the guest's maker wrote, and the key of one of its functions.
inline Program program(const std::filesystem::path& folder, const char* name) {
    Program p;
    std::string error;
    const bool good = nue::legacy::arm::load(folder / name, p, &error);
    if (!good) std::printf("  %s\n", error.c_str());
    CHECK(good);
    return p;
}
inline uint32_t key(const Program& p, const char* name) {
    for (const Function& f : p.functions) if (f.name == name) return uint32_t(f.address);
    std::printf("  no function %s\n", name);
    CHECK(false);
    return 0;
}

// The text with which something stopped; "" when it did not.
template <class F> std::string stopped(F&& f) {
    const StopHandler before = set_stop_handler([](const char* text) { throw std::runtime_error(text); });
    std::string said;
    try { f(); } catch (const std::runtime_error& e) { said = e.what(); }
    set_stop_handler(before);
    return said;
}
inline bool is(const std::string& text, const char* wanted) {               // CHECK_STR keeps pointers, and the texts here are made on the spot
    if (text == wanted) return true;
    std::printf("  is:     %s\n  wanted: %s\n", text.c_str(), wanted);
    return false;
}
inline bool has(const std::string& text, const char* part) {
    if (text.find(part) != std::string::npos) return true;
    std::printf("  not said: %s\n  in: %s\n", part, text.c_str());
    return false;
}

}  // namespace hand
