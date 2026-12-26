// The kernel's exports: what an executable of the console imports, by ordinal. The table is generated (src/legacy/xbox/loader/tools/gen_exports.py).
#pragma once
#include <cstdint>
#include <string_view>

namespace nue::legacy::xbox::loader {

enum class ExportKind : uint8_t { Stdcall, Fastcall, Cdecl, Data };
struct KernelExport { uint32_t ordinal; std::string_view name; ExportKind kind; uint32_t argument_bytes; };      // registers included, as in Name@bytes. Cdecl: 0

inline constexpr KernelExport kKernelExports[] = {
#define X(ordinal, name, kind, bytes) {ordinal, #name, ExportKind::kind, bytes},
#include "nue_legacy/xbox/loader/kernel_exports.inc"
#undef X
};
inline constexpr uint32_t kMaxOrdinal = 378;

constexpr const KernelExport* find_export(uint32_t ordinal) {
    for (const KernelExport& e : kKernelExports) if (e.ordinal == ordinal) return &e;
    return nullptr;
}
constexpr uint32_t ordinal_of(std::string_view name) {
    for (const KernelExport& e : kKernelExports) if (e.name == name) return e.ordinal;
    return 0;
}
// Functions that never come back: what follows a call of them is not code of the same path.
constexpr bool returns(uint32_t ordinal) {
    return ordinal != 95 && ordinal != 96 && ordinal != 49 && ordinal != 258 && ordinal != 352;      // KeBugCheck(Ex), HalReturnToFirmware, PsTerminateSystemThread, RtlRip
}

}  // namespace nue::legacy::xbox::loader
