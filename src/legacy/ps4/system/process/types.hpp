// The structures that the functions of this folder fill in, as the title has them in its memory. Their sizes are checked by the functions themselves: a title says which it expects.
#pragma once
#include <cstdint>

namespace nue::legacy::ps4::system::process {

struct SoftwareVersion { uint64_t bytes; char text[0x1C]; uint32_t number; };                           // " 9.000.001", 0x09000001
static_assert(sizeof(SoftwareVersion) == 0x28);

struct SegmentInfo { uint64_t address; uint32_t bytes; int32_t protection; };                            // 5 the code, 3 the data, 1 what is read-only once it is relocated
static_assert(sizeof(SegmentInfo) == 0x10);
inline constexpr uint32_t kSegments = 4;

struct ModuleInfo {
    uint64_t bytes;
    char name[256];
    SegmentInfo segments[kSegments];
    uint32_t segment_count;
    uint8_t fingerprint[20];
};
static_assert(sizeof(ModuleInfo) == 0x160);

struct ModuleInfoEx {
    uint64_t bytes;
    char name[256];
    int32_t handle;
    uint32_t tls_module;                                                    // the number __tls_get_addr takes
    uint64_t tls;                                                           // what a thread's copy starts as
    uint32_t tls_file_bytes, tls_bytes, tls_offset, tls_alignment;
    uint64_t init, fini;
    uint64_t reserved[2];
    uint64_t eh_frame_hdr, eh_frame;
    uint32_t eh_frame_hdr_bytes, eh_frame_bytes;
    SegmentInfo segments[kSegments];
    uint32_t segment_count, references;
};
static_assert(sizeof(ModuleInfoEx) == 0x1A8);

struct ModuleInfoForUnwind { uint64_t bytes; char name[256]; uint64_t eh_frame_hdr, eh_frame, eh_frame_bytes, code, code_bytes; };
static_assert(sizeof(ModuleInfoForUnwind) == 0x130);

struct TitleWorkaround { int32_t version, alignment; uint64_t bits[2]; };
struct AppInfo {
    int32_t app, mapping_flags, attribute_of_program, attribute2;
    char title_id[10];
    uint8_t debug_level, launch_flags, small_app_memory_flags, render_mode, debugger_output, required_hdcp;
    uint64_t preloaded_modules;
    int32_t attribute, has_param_sfo;
    TitleWorkaround workaround;
};
static_assert(sizeof(AppInfo) == 0x48);

struct ProcessTypeInfo { uint64_t bytes; int32_t type; uint32_t flags; };
static_assert(sizeof(ProcessTypeInfo) == 0x10);

struct Uuid { uint32_t time_low; uint16_t time_middle, time_high_and_version; uint8_t clock_high_and_variant, clock_low, node[6]; };
static_assert(sizeof(Uuid) == 16);

struct ResourceLimit { int64_t now, most; };                                // the most there is stands for "no limit"

struct TlsIndex { uint64_t module, offset; };                               // what the linker leaves for __tls_get_addr

}  // namespace nue::legacy::ps4::system::process
