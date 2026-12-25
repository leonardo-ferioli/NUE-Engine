// Configuration, the console's processor, the end of the title.
#include "nue_legacy/xone/system.hpp"

#include "nue/core.h"
#include "nue/storage.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace nue::legacy::xone {
namespace { SystemConfig& config() { static auto* c = new SystemConfig; return *c; } }


// The title's names ignore case. NUE's roots do so on every system, but not a native path: such a drive gets a root of its own ("xone-g:").
static void mount(Drive& drive) {
    const size_t colon = drive.root.find(':');
    if (drive.root.empty() || (colon != std::string::npos && colon > 1)) return;                         // "data:" and so on; "C:/" is native
    const std::string name = std::string("xone-") + char(drive.letter | 0x20);
    nue_vfs_unmount(name.c_str(), nullptr);
    nue_mount_desc desc{};
    desc.struct_size = sizeof desc;
    desc.root = name.c_str();
    desc.native_path = drive.root.c_str();
    if (!drive.writable) desc.flags = NUE_MOUNT_READ_ONLY;
    if (const nue_result r = nue_vfs_mount(&desc); r < 0) { NUE_LOGW("xone", "drive %c: %s: %s", drive.letter, drive.root.c_str(), nue_result_name(r)); return; }
    drive.root = name + ":";
}
void configure(const SystemConfig& value) {
    config() = value;
    for (Drive& drive : config().drives) mount(drive);
}
const SystemConfig& configuration() { return config(); }

// What a Jaguar reports, from AMD's public manual (BKDG for family 16h) for the feature bits: programs choose code paths with them, so nothing is claimed that
// the recompiled code of a console title was not compiled for.
void cpuid(X64Context& c) {
    const uint32_t leaf = uint32_t(c.r[RAX]), sub = uint32_t(c.r[RCX]);
    uint32_t a = 0, b = 0, cc = 0, d = 0;
    switch (leaf) {
    case 0: a = 0xD; std::memcpy(&b, "Auth", 4); std::memcpy(&d, "enti", 4); std::memcpy(&cc, "cAMD", 4); break;
    case 1:
        a = 0x00700F00;                                     // family 16h, model 0
        b = 8u << 16 | 8u << 8;                             // eight logical processors, 64-byte cache lines
        cc = 1u << 0 | 1u << 1 | 1u << 3 | 1u << 9 | 1u << 13 | 1u << 19 | 1u << 20 | 1u << 22 | 1u << 23 | 1u << 25 | 1u << 26 | 1u << 27 | 1u << 28 | 1u << 29;
        // SSE3, PCLMUL, MONITOR, SSSE3, CMPXCHG16B, SSE4.1, SSE4.2, MOVBE, POPCNT, AES, XSAVE, OSXSAVE, AVX, F16C
        d = 0x178BFBFF;
        break;
    case 7: if (sub == 0) b = 1u << 3; break;               // BMI1
    case 0xD: if (sub == 0) { a = 7; b = cc = 832; } else if (sub == 2) { a = 256; b = 576; } break;
    case 0x80000000: a = 0x80000008; break;
    case 0x80000001: cc = 1u << 0 | 1u << 5 | 1u << 6 | 1u << 8; d = 1u << 27 | 1u << 29 | 1u << 20 | 0x0183F3FF; break;       // LAHF, ABM, SSE4A, PREFETCHW; RDTSCP, 64-bit, NX
    case 0x80000002: std::memcpy(&a, "AMD ", 4); std::memcpy(&b, "Jagu", 4); std::memcpy(&cc, "ar  ", 4); break;
    case 0x80000006: cc = 2048u << 16 | 8u << 12 | 1u << 8 | 64; break;
    case 0x80000008: a = 48u << 8 | 40; cc = 7; break;
    default: break;
    }
    c.r[RAX] = a; c.r[RBX] = b; c.r[RCX] = cc; c.r[RDX] = d;
}
uint64_t rdtsc() { const uint64_t ns = uint64_t(nue_time_ns()); return ns + ns / 4 * 3 + ns % 4 * 3 / 4; }

void trap(X64Context& c, uint64_t address, const char* why) {
    uint64_t base = 0;
    for (uint32_t i = 0; i < bridge::tables.image_count; ++i) if (address - bridge::tables.images[i].base < bridge::tables.images[i].size) base = bridge::tables.images[i].base;
    const char* image = bridge::name_of(address);
    fatal("xone: the program stopped at %s+%llx: %s (rcx %llx, rdx %llx)", *image ? image : "?", static_cast<unsigned long long>(address - base), why ? why : "trap",
          static_cast<unsigned long long>(c.r[RCX]), static_cast<unsigned long long>(c.r[RDX]));
}

void exit_title(int code) {
    if (config().on_exit) config().on_exit(code);
    nue_log_flush();
    std::fflush(nullptr);
    std::_Exit(code);                                       // other guest threads are still running: no destructors
}

}  // namespace nue::legacy::xone
