// mmap of files (file_views.hpp).
#include "memory/file_views.hpp"
#include "memory/books.hpp"
#include "memory/functions.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/nid.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <mutex>
#include <vector>

namespace nue::legacy::ps4::system::memory {
namespace {

struct FileStat {                                                       // FreeBSD's struct stat, as far as it is needed here
    uint32_t device, inode;
    uint16_t mode, links;
    uint8_t before_size[60];
    int64_t size;
    uint8_t rest[40];
};
static_assert(offsetof(FileStat, mode) == 8 && offsetof(FileStat, size) == 72 && sizeof(FileStat) == 120);
constexpr uint32_t kKindOfFile = 0xF000, kDirectory = 0x4000, kRegular = 0x8000;
constexpr uint64_t kStep = kMiB;                                        // read and written at a time

// A function of the files' package. False: the layer has none of that name.
template <class R, class... A> bool file_call(const char* name, R& result, A... arguments) {
    const Nid nid = nid_of(name);
    const Export* e = find_export("libkernel", nid);
    if (!overridden("libkernel", nid) && (!e || !e->address)) return false;
    result = call_guest<R>(current(), resolve_import("libkernel", nid), arguments...);
    return true;
}
int32_t errno_of(int64_t result) { return static_cast<int32_t>(static_cast<uint32_t>(result) & 0xFFFF); }      // of a kernel error

// A shared one that can change its file: a descriptor of its own, where it begins, up to where the file goes, and whether the title was ever allowed to write into it. While it was
// not, the file is left alone: it may have changed since.
struct View { int32_t descriptor = -1; uint64_t offset = 0, bytes = 0; bool changes = false; };
struct Views { std::mutex mutex; std::map<uint64_t, View> list; };              // by Range::object. Never held together with Books::mutex
Views& views() { static auto* v = new Views; return *v; }

int32_t fill(uint64_t address, uint64_t bytes, int32_t descriptor, uint64_t offset) {
    for (uint64_t done = 0; done < bytes;) {
        int64_t got = 0;
        if (!file_call("sceKernelPread", got, descriptor, address + done, std::min(kStep, bytes - done), offset + done)) return kENODEV;
        if (got < 0) return errno_of(got);
        if (!got) return 0;                                             // the file has become shorter
        done += uint64_t(got);
    }
    return 0;
}

}  // namespace

int32_t map_file(uint64_t* address, uint64_t bytes, uint32_t protection, uint32_t flags, uint64_t alignment, int32_t descriptor, uint64_t offset) {
    if (descriptor < 0) return kEBADF;
    FileStat stat{};
    int32_t result = 0;
    if (!file_call("sceKernelFstat", result, descriptor, &stat)) {
        NUE_LOGW("ps4", "mmap of descriptor %d: the layer has no sceKernelFstat to ask about it", descriptor);
        return kEBADF;
    }
    if (result < 0) return errno_of(result);
    if ((stat.mode & kKindOfFile) == kDirectory) return kEINVAL;
    if ((stat.mode & kKindOfFile) != kRegular) {
        NUE_LOGW("ps4", "mmap of descriptor %d, which is no file and no memory (mode %o): not implemented", descriptor, unsigned(stat.mode));
        return kENODEV;
    }
    const uint64_t size = stat.size > 0 ? uint64_t(stat.size) : 0;
    if (offset > up(size, kPage) || bytes > up(size, kPage) - offset) return kEACCES;

    int32_t open_for = 2;                                               // O_RDONLY 0, O_WRONLY 1, O_RDWR 2
    if (file_call("sceKernelFcntl", open_for, descriptor, 3, int64_t(0)) && open_for >= 0) open_for &= 3;
    if (open_for == 1) return kEACCES;
    const bool shared = (flags & kMapShared) != 0, read_only = shared && open_for == 0;
    if (read_only) protection &= ~kWrites;                              // the console says nothing: the title finds out when it writes
    uint64_t at = *address;
    if (const int32_t error = map_flexible_as(&at, bytes, kCpuRead | kCpuWrite, flags, alignment, "anon", uint8_t(kFileView | (read_only ? kNeverWritable : 0)))) return error;
    close_views();
    const uint64_t held = offset < size ? std::min(bytes, size - offset) : 0;
    if (const int32_t error = fill(at, held, descriptor, offset)) {
        sceKernelMunmap(at, bytes);
        return error;
    }
    if (shared && !read_only) {
        int32_t own = -1;                                               // the title may close its own and go on with the view
        if (!file_call("sceKernelDup", own, descriptor) || own < 0) {
            NUE_LOGW("ps4", "mmap of descriptor %d: it cannot be kept, so what the title writes into the view stays out of the file", descriptor);
        } else {
            uint64_t object = 0;
            {
                Books& b = books();
                std::lock_guard lock(b.mutex);
                if (const Range* r = b.ranges.at(at)) object = r->object;
            }
            std::lock_guard lock(views().mutex);
            views().list[object] = {own, offset, held, (protection & kWrites) != 0};
        }
    }
    if (protection != (kCpuRead | kCpuWrite)) {
        int32_t error = 0;
        {
            Books& b = books();
            std::lock_guard lock(b.mutex);
            error = protect(b, at, at + bytes, protection);
        }
        if (error) { sceKernelMunmap(at, bytes); return error; }
    }
    *address = at;
    return 0;
}

void write_views(uint64_t first, uint64_t end) {
    struct Part { uint64_t address, bytes, offset; int32_t descriptor; };
    std::vector<Range> shown;
    {
        std::lock_guard lock(views().mutex);
        if (views().list.empty()) return;
    }
    {
        Books& b = books();
        std::lock_guard lock(b.mutex);
        for (Range& r : b.ranges.parts(first, end)) if (r.has(kFileView) && (r.protection & (kReads | kWrites))) shown.push_back(std::move(r));     // one that cannot be read has said what it had to
    }
    std::vector<Part> parts;
    {
        std::lock_guard lock(views().mutex);
        for (const Range& r : shown) {
            const auto v = views().list.find(r.object);
            if (v == views().list.end() || !v->second.changes || r.offset >= v->second.bytes) continue;
            parts.push_back({r.address, std::min(r.bytes, v->second.bytes - r.offset), v->second.offset + r.offset, v->second.descriptor});
        }
    }
    for (const Part& p : parts) {
        for (uint64_t done = 0; done < p.bytes;) {
            int64_t written = 0;
            if (!file_call("sceKernelPwrite", written, p.descriptor, p.address + done, std::min(kStep, p.bytes - done), p.offset + done)) written = kernel_error(kENODEV);
            if (written <= 0) {
                NUE_LOGW("ps4", "a file that the title changes through mmap could not be written (error %08x): the changes are lost", static_cast<unsigned>(written));
                return;
            }
            done += uint64_t(written);
        }
    }
}
void views_may_change(uint64_t first, uint64_t end) {
    {
        std::lock_guard lock(views().mutex);
        if (views().list.empty()) return;
    }
    std::vector<uint64_t> shown;
    {
        Books& b = books();
        std::lock_guard lock(b.mutex);
        for (const Range& r : b.ranges.parts(first, end)) if (r.has(kFileView)) shown.push_back(r.object);
    }
    std::lock_guard lock(views().mutex);
    for (const uint64_t object : shown) if (const auto v = views().list.find(object); v != views().list.end()) v->second.changes = true;
}
void close_views() {
    std::vector<uint64_t> shown;
    {
        std::lock_guard lock(views().mutex);
        if (views().list.empty()) return;
    }
    {
        Books& b = books();
        std::lock_guard lock(b.mutex);
        for (const auto& [address, r] : b.ranges.all()) if (r.has(kFileView)) shown.push_back(r.object);
    }
    std::vector<int32_t> closed;
    {
        std::lock_guard lock(views().mutex);
        for (auto v = views().list.begin(); v != views().list.end();) {
            if (std::find(shown.begin(), shown.end(), v->first) != shown.end()) { ++v; continue; }
            closed.push_back(v->second.descriptor);
            v = views().list.erase(v);
        }
    }
    int32_t result = 0;
    for (const int32_t descriptor : closed) file_call("sceKernelClose", result, descriptor);
}

}  // namespace nue::legacy::ps4::system::memory
