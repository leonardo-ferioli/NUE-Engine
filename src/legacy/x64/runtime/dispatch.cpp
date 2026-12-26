// The table of guest addresses (nue_legacy/x64/dispatch.hpp). After src/legacy/xone/bridge/bridge.cpp, which keeps the same table for the Xbox One layer.
#include "nue_legacy/x64/dispatch.hpp"

#include "nue/core.h"
#include "nue/vm.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace nue::legacy::x64 {
namespace {

constexpr uint64_t kSlotsBytes = 16ull << 20;      // address space for a million host functions; committed as they are added
constexpr uint64_t kCommitStep = 256ull << 10;

std::mutex g_mutex;
uint64_t g_used = 0, g_committed = 0;
nue_vm_region g_region = 0;
std::vector<std::vector<uint32_t>> g_granules;     // kept for ever: another thread may still be reading one
FatalHandler g_fatal = nullptr;
TraceCall g_trace = nullptr;

void nothing_there(X64Context& c) { unknown_target(c, tables.slots_base); }

void reserve() {                                   // with g_mutex
    if (g_region) return;
    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = kSlotsBytes;
    void* base = nullptr;
    if (nue_vm_reserve(&desc, &g_region, &base) != NUE_OK || nue_vm_commit(g_region, 0, kCommitStep, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK)
        fatal("x64: no address space for the table of host functions");
    g_committed = kCommitStep;
    *static_cast<Slot*>(base) = {&nothing_there, ""};          // the start is nobody's address
    g_used = sizeof(Slot);
    tables.slots_base = reinterpret_cast<uint64_t>(base);
    tables.slots_bytes = kSlotsBytes;
}

uint64_t read_return_address(const X64Context& c) {
    uint64_t from = 0;
    if (c.r[RSP] && !(c.r[RSP] & 7)) std::memcpy(&from, X64_MEM(c.r[RSP]), 8);
    return from;
}

const ImageMap* image_at(uint64_t address) {
    const uint32_t count = tables.image_count.load(std::memory_order_acquire);
    for (uint32_t i = 0; i < count; ++i)
        if (tables.images[i].size && address - tables.images[i].base < tables.images[i].size) return &tables.images[i];
    return nullptr;
}

}  // namespace

Tables tables;

void set_fatal_handler(FatalHandler handler) { g_fatal = handler; }

void fatal(const char* format, ...) {
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    nue_log_write(NUE_LOG_FATAL, "x64", nullptr, 0, "%s", text);
    nue_log_flush();
    std::fprintf(stderr, "%s\n", text);
    std::fflush(stderr);
    if (g_fatal) g_fatal(text);
    std::abort();
}

uint64_t add_host(X64Function* function, const char* name) {
    std::lock_guard lock(g_mutex);
    reserve();
    if (g_used == g_committed) {
        if (g_committed == kSlotsBytes) fatal("x64: too many host functions");
        if (nue_vm_commit(g_region, g_committed, kCommitStep, NUE_VM_READ | NUE_VM_WRITE) != NUE_OK) fatal("x64: no memory for the table of host functions");
        g_committed += kCommitStep;
    }
    const uint64_t address = tables.slots_base + g_used;
    *reinterpret_cast<Slot*>(static_cast<uintptr_t>(address)) = {function, name ? name : ""};
    g_used += sizeof(Slot);
    return address;
}

uint64_t hosts_base() {
    std::lock_guard lock(g_mutex);
    reserve();
    return tables.slots_base;
}

bool add_image(const char* name, uint64_t base, uint64_t size, const X64Entry* functions, uint32_t count) {
    std::lock_guard lock(g_mutex);
    const uint32_t index = tables.image_count.load(std::memory_order_relaxed);
    uint32_t place = index;
    for (uint32_t i = 0; i < index; ++i)
        if (!tables.images[i].size) { place = i; break; }
    if (place == kMaxImages || !count || !functions || !size) return false;
    for (uint32_t i = 1; i < count; ++i)
        if (functions[i].rva <= functions[i - 1].rva) return false;
    std::vector<uint32_t> first((functions[count - 1].rva >> 4) + 1);
    for (uint32_t granule = 0, k = 0; granule < first.size(); ++granule) {
        while (k < count && functions[k].rva < uint64_t(granule) * 16) ++k;
        first[granule] = k;
    }
    g_granules.push_back(std::move(first));
    ImageMap& image = tables.images[place];
    image.functions = functions;
    image.count = count;
    image.first = g_granules.back().data();
    image.granules = static_cast<uint32_t>(g_granules.back().size());
    std::snprintf(image.name, sizeof image.name, "%s", name ? name : "");
    image.base = base;
    std::atomic_thread_fence(std::memory_order_release);
    image.size = size;
    if (place == index) tables.image_count.store(index + 1, std::memory_order_release);
    return true;
}

void remove_image(uint64_t base) {
    std::lock_guard lock(g_mutex);
    const uint32_t count = tables.image_count.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < count; ++i)
        if (tables.images[i].size && tables.images[i].base == base) tables.images[i].size = 0;
}

X64Function* find(uint64_t address) {
    if (address - tables.slots_base < g_used) return (address & 15) ? nullptr : reinterpret_cast<const Slot*>(static_cast<uintptr_t>(address))->function;
    const ImageMap* image = image_at(address);
    if (!image) return nullptr;
    const uint64_t rva = address - image->base;
    if ((rva >> 4) >= image->granules) return nullptr;
    for (uint32_t k = image->first[rva >> 4]; k < image->count && image->functions[k].rva <= rva; ++k)
        if (image->functions[k].rva == rva) return image->functions[k].function;
    return nullptr;
}

const char* name_of(uint64_t address) {
    if (address - tables.slots_base < g_used) return (address & 15) ? "" : reinterpret_cast<const Slot*>(static_cast<uintptr_t>(address))->name;
    const ImageMap* image = image_at(address);
    return image ? image->name : "";
}

const char* describe(uint64_t address, char* out, size_t size) {
    if (address - tables.slots_base < g_used) {
        const char* name = name_of(address);
        std::snprintf(out, size, "%s", *name ? name : "a host function without a name");
    } else if (const ImageMap* image = image_at(address)) {
        std::snprintf(out, size, "%s+%llx", image->name, static_cast<unsigned long long>(address - image->base));
    } else {
        std::snprintf(out, size, "%llx", static_cast<unsigned long long>(address));
    }
    return out;
}

void set_trace(bool on, TraceCall log) {
    g_trace = log;
    tables.trace.store(on, std::memory_order_relaxed);
}

void trace_call(X64Context& c, const Slot& slot) {
    if (g_trace) return g_trace(c, slot);
    char from[96];
    describe(read_return_address(c), from, sizeof from);
    nue_log_write(NUE_LOG_DEBUG, "x64.call", nullptr, 0, "%s  rdi %llx rsi %llx rdx %llx rcx %llx r8 %llx r9 %llx  from %s", slot.name,
                  static_cast<unsigned long long>(c.r[RDI]), static_cast<unsigned long long>(c.r[RSI]), static_cast<unsigned long long>(c.r[RDX]),
                  static_cast<unsigned long long>(c.r[RCX]), static_cast<unsigned long long>(c.r[R8]), static_cast<unsigned long long>(c.r[R9]), from);
}

void unknown_target(X64Context& c, uint64_t target) {
    char where[96], from[96];
    const bool inside = image_at(target) != nullptr;
    describe(target, where, sizeof where);
    describe(read_return_address(c), from, sizeof from);
    fatal("x64: call to %s%s, where there is no function; from %s", where, inside ? "" : " (outside every image)", from);
}

}  // namespace nue::legacy::x64
