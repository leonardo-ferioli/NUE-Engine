// The table of guest addresses (bridge.hpp).
#include "nue_legacy/xone/bridge.hpp"

#include "nue/core.h"
#include "nue/vm.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>
#if defined(__ANDROID__)
#include <malloc.h>
#endif

namespace nue::legacy::xone {
namespace {

constexpr uint64_t kSlotsBytes = 16ull << 20;      // address space for a million host functions; committed as they are added
constexpr uint64_t kCommitStep = 256ull << 10;
constexpr uint64_t kTypesBytes = 1ull << 20;       // after them, the tables of the layer's own C++ types (cxx/types.hpp)

std::mutex g_mutex;
uint64_t g_used = 0, g_committed = 0, g_types_used = 0;
nue_vm_region g_region = 0;
std::vector<std::vector<uint32_t>> g_granules;     // kept for ever: another thread may still be reading one
FatalHandler g_fatal = nullptr;

// Programs for x86-64 know that an address has 48 bits and use the others for themselves. Android's allocator puts a mark in the highest byte of what it gives, so
// that is switched off as soon as the program is loaded, before the layer makes its first object. (Android 11 only lets the application's manifest do it.)
const bool g_plain_addresses = [] {
#if defined(__ANDROID__)
    mallopt(M_BIONIC_SET_HEAP_TAGGING_LEVEL, M_HEAP_TAGGING_LEVEL_NONE);
#endif
    void* p = std::malloc(64);
    const bool plain = (reinterpret_cast<uint64_t>(p) >> 47) == 0;
    std::free(p);
    return plain;
}();

void returned_too_far(X64Context&) { fatal("xone: guest code returned to the host's frame twice, or called the return address"); }

void nothing_there(X64Context& c) { bridge::unknown_target(c, bridge::tables.slots_base); }
void reserve() {                                   // with g_mutex
    if (g_region) return;
    if (!g_plain_addresses) NUE_LOGW("xone", "the addresses of this system's heap have more than 47 bits, which titles may not expect; on Android 11 add android:allowNativeHeapPointerTagging=\"false\" to the manifest");
    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = kSlotsBytes + kTypesBytes;
    void* base = nullptr;
    if (nue_vm_reserve(&desc, &g_region, &base) != NUE_OK || nue_vm_commit(g_region, kSlotsBytes, kTypesBytes, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK
        || nue_vm_commit(g_region, 0, kCommitStep, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK) fatal("xone: no address space for the table of host functions");
    g_committed = kCommitStep;
    *static_cast<bridge::Slot*>(base) = {&nothing_there, ""};         // the start is nobody's address: relative to it, 0 says "none" in those tables
    g_used = sizeof(bridge::Slot);
    bridge::tables.slots_base = reinterpret_cast<uint64_t>(base);
    bridge::tables.slots_bytes = kSlotsBytes;
}

}  // namespace

void set_fatal_handler(FatalHandler handler) { g_fatal = handler; }

void fatal(const char* format, ...) {
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    nue_log_write(NUE_LOG_FATAL, "xone", nullptr, 0, "%s", text);
    nue_log_flush();
    std::fprintf(stderr, "%s\n", text);
    std::fflush(stderr);
    if (g_fatal) g_fatal(text);
    std::abort();
}

uint64_t return_address() {
    static const uint64_t address = bridge::add_host(&returned_too_far, "return to the host");
    return address;
}

void set_guest_call(GuestCall call, GuestCall start) { detail::guest_call = call ? call : &detail::enter_guest; detail::guest_start = start ? start : detail::guest_call; }
uint64_t detail::enter_guest(X64Context& c, uint64_t target, const uint64_t* arguments, uint32_t count) {
    static constexpr unsigned kInteger[4] = {RCX, RDX, R8, R9};
    const uint64_t saved = c.r[RSP], frame = (saved - 8 * uint64_t(count < 4 ? 4 : count)) & ~uint64_t(15), back = return_address();
    for (uint32_t i = 0; i < count; ++i) {
        if (i < 4) c.r[kInteger[i]] = arguments[i];
        else std::memcpy(reinterpret_cast<void*>(frame + 8 * uint64_t(i)), &arguments[i], 8);
    }
    std::memcpy(reinterpret_cast<void*>(frame - 8), &back, 8);
    c.r[RSP] = frame - 8;
    bridge::call(c, target);
    c.r[RSP] = saved;
    return c.r[RAX];
}

namespace bridge {

Tables tables;

uint64_t add_host(X64Function* function, const char* name) {
    std::lock_guard lock(g_mutex);
    reserve();
    if (g_used == g_committed) {
        if (g_committed == kSlotsBytes) fatal("xone: too many host functions");
        if (nue_vm_commit(g_region, g_committed, kCommitStep, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK) fatal("xone: no memory for the table of host functions");
        g_committed += kCommitStep;
    }
    const uint64_t address = tables.slots_base + g_used;
    *reinterpret_cast<Slot*>(address) = {function, name ? name : ""};
    g_used += sizeof(Slot);
    return address;
}

uint64_t types_image() { std::lock_guard lock(g_mutex); reserve(); return tables.slots_base; }
uint32_t types_image_size() { return uint32_t(kSlotsBytes + kTypesBytes); }
void* types_memory(uint64_t bytes) {
    std::lock_guard lock(g_mutex);
    reserve();
    bytes = (bytes + 15) & ~uint64_t(15);
    if (g_types_used + bytes > kTypesBytes) fatal("xone: no more room for the layer's C++ types");
    return reinterpret_cast<void*>(tables.slots_base + kSlotsBytes + std::exchange(g_types_used, g_types_used + bytes));
}

bool add_image(const char* name, uint64_t base, uint64_t size, const X64Entry* functions, uint32_t count) {
    std::lock_guard lock(g_mutex);
    const uint32_t index = tables.image_count.load(std::memory_order_relaxed);
    uint32_t place = index;
    for (uint32_t i = 0; i < index; ++i) if (!tables.images[i].size) { place = i; break; }
    if (place == kMaxImages || !count) return false;
    for (uint32_t i = 1; i < count; ++i) if (functions[i].rva <= functions[i - 1].rva) return false;
    std::vector<uint32_t> first((functions[count - 1].rva >> 4) + 1);
    for (uint32_t granule = 0, k = 0; granule < first.size(); ++granule) {
        while (k < count && functions[k].rva < granule * 16) ++k;
        first[granule] = k;
    }
    g_granules.push_back(std::move(first));
    ImageMap& image = tables.images[place];
    image.functions = functions;
    image.count = count;
    image.first = g_granules.back().data();
    image.granules = static_cast<uint32_t>(g_granules.back().size());
    std::snprintf(image.name, sizeof image.name, "%s", name);
    image.base = base;
    std::atomic_thread_fence(std::memory_order_release);
    image.size = size;
    if (place == index) tables.image_count.store(index + 1, std::memory_order_release);
    return true;
}

void remove_image(uint64_t base) {
    std::lock_guard lock(g_mutex);
    for (uint32_t i = 0; i < tables.image_count; ++i) if (tables.images[i].base == base) tables.images[i].size = 0;
}

X64Function* find(uint64_t address) {
    if (address - tables.slots_base < g_used) return (address & 15) ? nullptr : reinterpret_cast<const Slot*>(address)->function;
    for (uint32_t i = 0; i < tables.image_count.load(std::memory_order_acquire); ++i) {
        const ImageMap& image = tables.images[i];
        const uint64_t rva = address - image.base;
        if (rva >= image.size || (rva >> 4) >= image.granules) continue;
        for (uint32_t k = image.first[rva >> 4]; k < image.count && image.functions[k].rva <= rva; ++k) if (image.functions[k].rva == rva) return image.functions[k].function;
    }
    return nullptr;
}

const char* name_of(uint64_t address) {
    if (address - tables.slots_base < g_used) return (address & 15) ? "" : reinterpret_cast<const Slot*>(address)->name;
    for (uint32_t i = 0; i < tables.image_count.load(std::memory_order_acquire); ++i) if (address - tables.images[i].base < tables.images[i].size) return tables.images[i].name;
    return "";
}

void set_trace(bool on) { tables.trace = on; }

void trace_call(X64Context& c, const Slot& slot) {
    uint64_t from = 0;
    std::memcpy(&from, reinterpret_cast<const void*>(c.r[RSP]), 8);
    uint64_t base = 0;
    for (uint32_t i = 0; i < tables.image_count.load(std::memory_order_acquire); ++i) if (from - tables.images[i].base < tables.images[i].size) base = tables.images[i].base;
    nue_log_write(NUE_LOG_DEBUG, "xone.call", nullptr, 0, "%s(%llx, %llx, %llx, %llx) from +%llx", slot.name, (unsigned long long)c.r[RCX], (unsigned long long)c.r[RDX],
                  (unsigned long long)c.r[R8], (unsigned long long)c.r[R9], (unsigned long long)(from - base));
}

void unknown_target(X64Context& c, uint64_t target) {
    uint64_t from = 0;
    if (c.r[RSP] && !(c.r[RSP] & 7)) std::memcpy(&from, reinterpret_cast<const void*>(c.r[RSP]), 8);
    const char *module = name_of(target), *caller = name_of(from);
    uint64_t module_base = 0, caller_base = 0;
    for (uint32_t i = 0; i < tables.image_count; ++i) {
        if (target - tables.images[i].base < tables.images[i].size) module_base = tables.images[i].base;
        if (from - tables.images[i].base < tables.images[i].size) caller_base = tables.images[i].base;
    }
    fatal("xone: call to %llx (%s+%llx), where there is no function; from %s+%llx", (unsigned long long)target, *module ? module : "outside every image",
          (unsigned long long)(target - module_base), *caller ? caller : "?", (unsigned long long)(from - caller_base));
}

}  // namespace bridge
}  // namespace nue::legacy::xone
