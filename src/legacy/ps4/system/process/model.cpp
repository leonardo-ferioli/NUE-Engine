// Which console this is: its model, its system's version, its processors. A console as the shops sold it, of the model that SystemConfig::neo says, with nothing of a developer's.
#include "process/functions.hpp"
#include "process/title_parameters.hpp"

#include "memory/limits.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/system/system.hpp"
#include "threads/pthread.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>

namespace nue::legacy::ps4::system::process {
namespace {

bool neo() { return system_configuration().neo; }
const Module* program() { return module_by_handle(0); }

// 9.00, or the version the title was written for if that is newer: no title finds a system older than itself, which on a console could not have started it.
uint32_t system_version() {
    constexpr uint32_t kSystem = 0x09000001;
    const Module* const p = program();
    return p ? std::max(kSystem, p->sdk_version) : kSystem;
}

}  // namespace

uint64_t sceKernelGetProcParam() { const Module* const p = program(); return p ? p->process_param : 0; }

int32_t sceKernelGetCompiledSdkVersion(uint32_t* out) {
    if (!out) return kernel_error(kEINVAL);
    const Module* const p = program();
    if (!p || !p->process_param) return kernel_error(kENOENT);
    *out = p->sdk_version;
    return 0;
}
int32_t sceKernelGetSystemSwVersion(SoftwareVersion* out) {
    if (!out) return 0;
    const uint32_t v = system_version();
    std::snprintf(out->text, sizeof out->text, "%2x.%03x.%03x", v >> 24, v >> 12 & 0xFFF, v & 0xFFF);
    out->number = v;
    return 0;
}
int32_t sceKernelGetAllowedSdkVersionOnSystem(uint32_t* out) {
    if (!out) return kernel_error(kEINVAL);
    *out = system_version() | 0xFFF;
    return 0;
}

int32_t sceKernelIsNeoMode() { return neo(); }
int32_t sceKernelHasNeoMode() { return neo(); }
int32_t sceKernelIsAuthenticNeo() { return neo(); }
int32_t sceKernelSwitchToNeoMode() { return neo() ? 0 : kernel_error(kENODEV); }
int32_t sceKernelIsCEX() { return 1; }
uint32_t sceKernelGetMainSocId() { return neo() ? 0x740F30 : 0x710F10; }
uint64_t sceKernelGetCpuFrequency() { return neo() ? 2'133'000'000ull : 1'594'000'000ull; }

// How many of the eight processors the title has for itself: 0 six; 5 seven; 2 what its param.sfo leaves for the program to choose.
int32_t sceKernelGetCpumode() {
    const uint32_t attributes = title_parameters().number("ATTRIBUTE");
    if (!(attributes & kSevenProcessors)) return 0;
    return attributes & kSixProcessors ? 2 : 5;
}

// One of those that the title lets the thread use, always the same one: threads are the host's here and move as it likes. Titles take it for the number of a cache or a pool of
// their own, and lock that.
int32_t sceKernelGetCurrentCpu() {
    const Pthread& t = self();
    const uint32_t processors = std::clamp(system_configuration().processors, 1u, 32u);
    uint64_t allowed = t.affinity & ((uint64_t(1) << processors) - 1);
    if (!allowed) return 0;
    for (uint32_t skip = t.id % uint32_t(std::popcount(allowed)); skip; --skip) allowed &= allowed - 1;
    return std::countr_zero(allowed);
}

}  // namespace nue::legacy::ps4::system::process
