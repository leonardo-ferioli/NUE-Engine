// sceKernelGetModuleInfo and the others that describe a module, among them the unwinder's way to .eh_frame.
#include "process/module_info.hpp"
#include "process/functions.hpp"
#include "process/loads.hpp"
#include "process/system_modules.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::ps4::system::process {
namespace {

enum SegmentProtection : int32_t { kReadOnly = 1, kData = 3, kCode = 5 };

template <class Info> void name_and_segments(Info& out, std::string_view name) {
    out = {};
    out.bytes = sizeof out;
    std::memcpy(out.name, name.data(), std::min(name.size(), sizeof out.name - 1));
}
template <class Info> void put_segments(Info& out, const Module& m) {
    const std::vector<SegmentInfo> all = segments_of(m);
    out.segment_count = uint32_t(std::min<size_t>(all.size(), kSegments));
    std::copy_n(all.begin(), out.segment_count, out.segments);
}

}  // namespace

bool is_loaded(const Module& m) { return m.program || m.needed || m.started; }

const Module* loaded_module(int32_t handle) {
    const Module* const m = handle >= 0 && handle < kFirstSystemModule ? module_by_handle(handle) : nullptr;
    return m && is_loaded(*m) ? m : nullptr;
}

std::vector<SegmentInfo> segments_of(const Module& m) {
    std::vector<SegmentInfo> all;
    for (const ModuleSegment& s : m.segments)                               // bits of the protection: 1 read, 2 write, 4 execute
        all.push_back({s.address, uint32_t(s.bytes), s.protection & 4 ? kCode : s.protection & 2 ? kData : kReadOnly});
    const auto place = [](const SegmentInfo& s) { return s.protection == kCode ? 0 : s.protection == kData ? 1 : 2; };
    std::stable_sort(all.begin(), all.end(), [&](const SegmentInfo& a, const SegmentInfo& b) { return place(a) < place(b); });
    return all;
}

const Module* loaded_module_at(uint64_t address, uint32_t where) {
    const Module* const m = module_at(address);
    if (!m || !is_loaded(*m)) return nullptr;
    for (const SegmentInfo& s : segments_of(*m)) {
        const uint32_t kind = s.protection == kCode ? 1 : s.protection == kData ? 2 : 4;
        if ((kind & where) && address - s.address < s.bytes) return m;
    }
    return nullptr;
}

bool describe(int32_t handle, ModuleInfo& out) {
    if (const Module* const m = loaded_module(handle)) {
        name_and_segments(out, m->name);
        put_segments(out, *m);
        std::memcpy(out.fingerprint, m->fingerprint, sizeof out.fingerprint);
        return true;
    }
    const std::string name = system_module_name(handle);
    if (name.empty()) return false;
    name_and_segments(out, name);
    return true;
}

bool describe(int32_t handle, ModuleInfoEx& out) {
    if (const Module* const m = loaded_module(handle)) {
        name_and_segments(out, m->name);
        put_segments(out, *m);
        out.handle = handle;
        out.tls_module = m->tls_module;
        out.tls = m->tls;
        out.tls_file_bytes = uint32_t(m->tls_file_bytes);
        out.tls_bytes = uint32_t(m->tls_bytes);
        out.tls_offset = uint32_t(m->tls_offset);
        out.tls_alignment = uint32_t(m->tls_alignment);
        out.init = m->init;
        out.fini = m->fini;
        out.eh_frame_hdr = m->eh_frame_hdr;
        out.eh_frame = m->eh_frame;
        out.eh_frame_hdr_bytes = uint32_t(m->eh_frame_hdr_bytes);
        out.eh_frame_bytes = uint32_t(m->eh_frame_bytes);
        out.references = uint32_t(std::max(1, loads_of(handle)));
        return true;
    }
    const std::string name = system_module_name(handle);
    if (name.empty()) return false;
    name_and_segments(out, name);
    out.handle = handle;
    out.references = 1;
    return true;
}

// ---------------------------------------------------------------------------------------------------- the functions
int32_t sceKernelGetModuleInfo(int32_t handle, ModuleInfo* out) {
    if (!out) return kernel_error(kEFAULT);
    if (out->bytes != sizeof *out) return kernel_error(kEINVAL);
    ModuleInfo info;
    if (!describe(handle, info)) return kernel_error(kESRCH);
    info.bytes = 0;                                                         // the console's leaves it so, here and in ...Internal, and not in the others
    *out = info;
    return 0;
}
int32_t sceKernelGetModuleInfo2(int32_t handle, ModuleInfo* out) {
    if (!out) return kernel_error(kEFAULT);
    if (out->bytes != sizeof *out) return kernel_error(kEINVAL);
    if (!system_module_name(handle).empty()) return kernel_error(kEPERM);
    ModuleInfo info;
    if (!describe(handle, info)) return kernel_error(kESRCH);
    *out = info;
    return 0;
}
int32_t sceKernelGetModuleInfoInternal(int32_t handle, ModuleInfoEx* out) {
    if (!out) return kernel_error(kEFAULT);
    if (out->bytes != sizeof *out) return kernel_error(kEINVAL);
    ModuleInfoEx info;
    if (!describe(handle, info)) return kernel_error(kESRCH);
    info.bytes = 0;
    *out = info;
    return 0;
}
int32_t sceKernelGetModuleInfoFromAddr(uint64_t address, uint32_t where, ModuleInfoEx* out) {
    if (where != 1 && where != 2) {
        if (out) *out = {};
        return kernel_error(kEINVAL);
    }
    if (!out) return kernel_error(kEFAULT);
    const Module* const m = loaded_module_at(address, where);
    if (!m) { *out = {}; return kernel_error(kESRCH); }
    describe(m->handle, *out);
    return 0;
}
int32_t sceKernelGetModuleInfoForUnwind(uint64_t address, uint32_t where, ModuleInfoForUnwind* out) {
    if (where != 1 && where != 2) {
        if (out) *out = {};
        return kernel_error(kEINVAL);
    }
    if (!out) return kernel_error(kEFAULT);
    const uint64_t bytes = out->bytes;
    if (bytes < sizeof *out) return kernel_error(kEINVAL);
    const Module* const m = loaded_module_at(address, where);
    *out = {};
    if (!m) return kernel_error(kESRCH);
    out->bytes = bytes;
    std::memcpy(out->name, m->name.data(), std::min(m->name.size(), sizeof out->name - 1));
    out->eh_frame_hdr = m->eh_frame_hdr;
    out->eh_frame = m->eh_frame;
    out->eh_frame_bytes = m->eh_frame_bytes;
    if (const std::vector<SegmentInfo> all = segments_of(*m); !all.empty()) { out->code = all[0].address; out->code_bytes = all[0].bytes; }
    return 0;
}
int32_t internal_module_segment(uint64_t, uint64_t address, SegmentInfo* out) {
    if (!out) return kernel_error(kEFAULT);
    const Module* const m = loaded_module_at(address, 7);
    if (!m) return kernel_error(kESRCH);
    const std::vector<SegmentInfo> all = segments_of(*m);
    *out = all.empty() ? SegmentInfo{} : all[0];
    return 0;
}

// One field of a module by its number, as the start code of a C library asks for it.
int32_t dynlib_get_obj_member(int32_t handle, uint32_t field, uint64_t* out) {
    if (!out) return posix_error(kEFAULT);
    const Module* const m = loaded_module(handle);
    if (!m) return posix_error(kESRCH);
    switch (field) {
    case 1: *out = m->init; return 0;
    case 2: *out = m->fini; return 0;
    case 3: *out = m->eh_frame_hdr; return 0;
    case 4: *out = m->eh_frame; return 0;
    case 7: *out = m->tls; return 0;
    case 8: *out = m->program ? m->process_param : m->module_param; return 0;
    default: return posix_error(kEINVAL);
    }
}

}  // namespace nue::legacy::ps4::system::process
