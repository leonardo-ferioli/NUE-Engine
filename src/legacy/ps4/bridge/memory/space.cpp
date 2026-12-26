// The window a title lives in (memory.hpp), over nue/vm.h: one reservation, a list of what is free in it, and what each of the console's pages is.
//
// This version has no second view of physical memory (Space::aliases is false): that needs memory that is shared with itself, which nue/vm.h does not have. Package
// ps4-bridge-memory writes it, and the console's own addresses where the host has holes in them.
#include "nue_legacy/ps4/bridge/memory.hpp"

#include "nue/core.h"
#include "nue/vm.h"

#include <condition_variable>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace nue::legacy::ps4 {
namespace {

constexpr uint64_t kGiB = 1ull << 30, kUserArea = 0x1000000000ull, kUserEnd = 0xFC00000000ull;
constexpr uint64_t kPagesPerPart = 4096;               // the table of pages is made in parts of 64 MiB, as they are used

struct State {
    std::mutex mutex;
    std::condition_variable released;
    Space space;
    nue_vm_region region = 0;
    std::map<uint64_t, uint64_t> free;                 // start -> bytes
    std::unordered_map<uint64_t, std::unique_ptr<uint8_t[]>> pages;      // 0: not committed; else 0x80 | protection
    std::map<uint64_t, std::pair<uint64_t, uint64_t>> physical;          // address -> offset, bytes
    int held = 0;
};
State& state() { static auto* s = new State; return *s; }

uint32_t host_protection(uint32_t p) { return (p & (kCpuRead | kCpuExecute | kGpuRead) ? uint32_t(NUE_VM_READ) : 0) | (p & (kCpuWrite | kGpuWrite) ? uint32_t(NUE_VM_READ | NUE_VM_WRITE) : 0); }
bool whole_pages(uint64_t address, uint64_t size) { return size && !((address | size) & (kPage - 1)); }
bool inside(const State& s, uint64_t address, uint64_t size) { return address >= s.space.base && size <= s.space.size && address - s.space.base <= s.space.size - size; }

uint8_t* page(State& s, uint64_t address, bool make) {
    const uint64_t n = (address - s.space.base) / kPage;
    auto& part = s.pages[n / kPagesPerPart];
    if (!part) { if (!make) return nullptr; part = std::make_unique<uint8_t[]>(kPagesPerPart); }
    return &part[n % kPagesPerPart];
}
bool committed(State& s, uint64_t address, uint64_t size) {
    for (uint64_t a = address; a < address + size; a += kPage) { const uint8_t* p = page(s, a, false); if (!p || !*p) return false; }
    return true;
}
void mark(State& s, uint64_t address, uint64_t size, uint8_t value) { for (uint64_t a = address; a < address + size; a += kPage) if (uint8_t* p = page(s, a, value != 0)) *p = value; }

bool reserve(State& s, uint64_t base, uint64_t size) {
    nue_vm_reserve_desc desc{};
    desc.struct_size = sizeof desc;
    desc.size = size;
    desc.preferred = reinterpret_cast<const void*>(static_cast<uintptr_t>(base));
    desc.flags = NUE_VM_RESERVE_EXACT;
    void* at = nullptr;
    if (nue_vm_reserve(&desc, &s.region, &at) != NUE_OK) return false;
    s.space.base = reinterpret_cast<uint64_t>(at);
    s.space.size = size;
    s.space.console_addresses = s.space.base <= kUserArea && s.space.base + size >= kUserEnd;
    s.free[s.space.base] = size;
    return true;
}

bool create(State& s, const SpaceConfig& config, std::string* error) {         // with the lock
    if (s.space.size) return true;
    if (config.base) { if (config.size && reserve(s, config.base, config.size)) return true; }
    else if (config.size) { for (uint64_t base = kUserArea; base + config.size <= kGpuAddressLimit; base += 16 * kGiB) if (reserve(s, base, config.size)) return true; }
    else {
        if (reserve(s, kUserArea, kUserEnd - kUserArea)) return true;
        for (uint64_t size = 256 * kGiB; size >= 2 * kGiB; size /= 2)
            for (uint64_t base = kUserArea; base + size <= kGpuAddressLimit; base += size < 32 * kGiB ? 16 * kGiB : size / 2)
                if (reserve(s, base, size)) return true;
    }
    if (error) *error = "ps4: no room below 1 TiB in this process's address space for the title's memory";
    return false;
}
State& ready(std::unique_lock<std::mutex>& lock) {
    State& s = state();
    lock = std::unique_lock(s.mutex);
    if (!s.space.size) create(s, {}, nullptr);
    return s;
}

}  // namespace

bool create_space(const SpaceConfig& config, std::string* error) { State& s = state(); std::lock_guard lock(s.mutex); return create(s, config, error); }
const Space& space() { return state().space; }

uint64_t reserve_range(uint64_t hint, uint64_t size, uint64_t alignment, bool exact) {
    if (!whole_pages(exact ? hint : 0, size)) return 0;
    if (alignment < kPage) alignment = kPage;
    std::unique_lock<std::mutex> lock;
    State& s = ready(lock);
    for (int pass = 0; pass < 2; ++pass) {             // from the hint on, then from the start
        for (auto it = s.free.begin(); it != s.free.end(); ++it) {
            const uint64_t begin = it->first, bytes = it->second, end = begin + bytes;
            uint64_t at = begin;
            if (hint && (pass == 0 || exact) && at < hint) at = hint;
            if (!exact) at = (at + alignment - 1) / alignment * alignment;
            if (at < begin || at >= end || end - at < size) continue;
            if (exact && at != hint) return 0;
            s.free.erase(it);
            if (at > begin) s.free[begin] = at - begin;
            if (end > at + size) s.free[at + size] = end - (at + size);
            return at;
        }
        if (!hint || exact) break;
    }
    return 0;
}

bool range_is_free(uint64_t address, uint64_t size) {
    std::unique_lock<std::mutex> lock;
    State& s = ready(lock);
    auto it = s.free.upper_bound(address);
    if (it == s.free.begin()) return false;
    --it;
    return address - it->first <= it->second && size <= it->second - (address - it->first);
}

void release_range(uint64_t address, uint64_t size) {
    if (!whole_pages(address, size)) return;
    decommit_pages(address, size);
    std::unique_lock<std::mutex> lock;
    State& s = ready(lock);
    if (!inside(s, address, size)) return;
    auto next = s.free.lower_bound(address);
    if (next != s.free.end() && next->first == address + size) { size += next->second; next = s.free.erase(next); }
    if (next != s.free.begin()) { auto before = std::prev(next); if (before->first + before->second == address) { before->second += size; return; } }
    s.free[address] = size;
}

bool commit_pages(uint64_t address, uint64_t size, uint32_t protection) {
    std::unique_lock<std::mutex> lock;
    State& s = ready(lock);
    if (!whole_pages(address, size) || !inside(s, address, size)) return false;
    s.released.wait(lock, [&] { return s.held == 0; });
    if (nue_vm_commit(s.region, address - s.space.base, size, host_protection(protection)) != NUE_OK) return false;
    mark(s, address, size, uint8_t(0x80 | (protection & 0x3F)));
    return true;
}
bool protect_pages(uint64_t address, uint64_t size, uint32_t protection) {
    std::unique_lock<std::mutex> lock;
    State& s = ready(lock);
    if (!whole_pages(address, size) || !inside(s, address, size) || !committed(s, address, size)) return false;
    s.released.wait(lock, [&] { return s.held == 0; });
    if (nue_vm_protect(s.region, address - s.space.base, size, host_protection(protection)) != NUE_OK) return false;
    mark(s, address, size, uint8_t(0x80 | (protection & 0x3F)));
    return true;
}
bool decommit_pages(uint64_t address, uint64_t size) {
    std::unique_lock<std::mutex> lock;
    State& s = ready(lock);
    if (!whole_pages(address, size) || !inside(s, address, size)) return false;
    s.released.wait(lock, [&] { return s.held == 0; });
    bool good = true;
    for (uint64_t a = address; a < address + size;) {  // runs of committed pages
        uint64_t end = a;
        while (end < address + size && committed(s, end, kPage)) end += kPage;
        if (end > a) { good = nue_vm_decommit(s.region, a - s.space.base, end - a) == NUE_OK && good; mark(s, a, end - a, 0); a = end; }
        else a += kPage;
    }
    return good;
}

bool map_physical(uint64_t address, uint64_t size, uint64_t offset, uint32_t protection) {
    {
        std::unique_lock<std::mutex> lock;
        State& s = ready(lock);
        for (const auto& [at, m] : s.physical) if (offset < m.first + m.second && m.first < offset + size) return false;      // shown already, and there is one view only
        s.physical[address] = {offset, size};
    }
    if (commit_pages(address, size, protection)) return true;
    std::lock_guard lock(state().mutex);
    state().physical.erase(address);
    return false;
}
bool unmap_physical(uint64_t address, uint64_t size) {
    {
        std::lock_guard lock(state().mutex);
        state().physical.erase(address);
    }
    return decommit_pages(address, size);
}

bool hold_memory(const void* memory, uint64_t bytes, const std::function<void()>& use) {
    const uint64_t address = reinterpret_cast<uint64_t>(memory);
    State& s = state();
    {
        std::lock_guard lock(s.mutex);
        if (s.space.size && inside(s, address, bytes)) {   // memory outside the window is the host's: it is there
            const uint64_t first = address & ~(kPage - 1);
            for (uint64_t a = first; a < address + bytes; a += kPage) { const uint8_t* p = page(s, a, false); if (!p || !(*p & (kCpuRead | kCpuWrite | kGpuRead | kGpuWrite))) return false; }
        }
        ++s.held;
    }
    struct Release { State& s; ~Release() { std::lock_guard lock(s.mutex); if (--s.held == 0) s.released.notify_all(); } } release{s};
    use();
    return true;
}

}  // namespace nue::legacy::ps4
