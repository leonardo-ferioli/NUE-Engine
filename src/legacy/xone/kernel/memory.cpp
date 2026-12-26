// VirtualAlloc over nue_vm, the process heap, XMemAlloc.
#include "kernel/address_ranges.hpp"
#include "kernel/api.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <map>
#include <shared_mutex>
#include <thread>

namespace nue::legacy::xone::kernel {
namespace {

constexpr uint64_t kPage = 4096, kGranularity = 65536;
constexpr uint32_t kCommit = 0x1000, kReserve = 0x2000, kDecommit = 0x4000, kRelease = 0x8000, kLargePages = 0x20000000, kFourMegabytePages = 0x80000000;

// The guest's pages are 4 KiB; the host's can be larger (16 KiB on some ARM64 systems). What each guest page is lives here, and a host page has what its guest
// pages need between them. The console's extra bits (graphics memory, GPU access, caching) change nothing: there is one kind of memory.
struct Region {
    nue_vm_region vm = 0;
    uint64_t base = 0, size = 0;
    uint32_t protect = 0;                                   // as given when it was reserved
    std::vector<uint8_t> pages;                             // 0 not committed, else 1 + index in kProtections
};
constexpr uint32_t kProtections[] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
constexpr uint32_t kAccess[] = {0, NUE_VM_READ, NUE_VM_READ | NUE_VM_WRITE, NUE_VM_READ | NUE_VM_WRITE, NUE_VM_READ, NUE_VM_READ, NUE_VM_READ | NUE_VM_WRITE, NUE_VM_READ | NUE_VM_WRITE};
int protection_index(uint32_t p) {                          // -1 when not exactly one of the eight is there
    for (int i = 0; i < 8; ++i) if ((p & 0xFF) == kProtections[i]) return i;
    return -1;
}

std::shared_mutex g_mutex;
std::map<uint64_t, Region>& regions() { static auto* map = new std::map<uint64_t, Region>; return *map; }
// Addresses that VirtualFree gave back and that nobody has since, as far as the layer knows.
AskedRanges& released() { static auto* set = new AskedRanges; return *set; }
uint64_t g_simulated_page = 0;
uint64_t host_page() {
    if (g_simulated_page) return g_simulated_page;
    static const uint64_t size = [] { nue_vm_info i{}; i.struct_size = sizeof i; nue_vm_get_info(&i); return uint64_t(std::max<uint32_t>(i.page_size, 4096)); }();
    return size;
}
Region* region_of(uint64_t address) {
    auto it = regions().upper_bound(address);
    if (it == regions().begin()) return nullptr;
    Region& r = std::prev(it)->second;
    return address - r.base < r.size ? &r : nullptr;
}
uint64_t extent(const Region& r) { return round_up(r.size, kGranularity); }        // what it takes of the address space
uint64_t error(uint32_t code) { set_last_error(code); return 0; }

// Runs `change(lock, why)` with g_mutex, and sets the error `why` without it: a thread that the layer sees for the first time gets a stack and runs the title's
// callbacks at that point, and those use memory.
template <typename F> auto changing(F&& change) {
    uint32_t why = 0;
    const auto result = [&] { std::unique_lock lock(g_mutex); return change(lock, why); }();
    if (why) set_last_error(why);
    return result;
}

// Memory that somebody reads from outside the title's code (hold_memory). Only the change that would take away what is being read waits, and g_mutex is free meanwhile.
struct Held { uint64_t first, end; std::thread::id by; };
struct Holds {
    std::vector<Held> now, wanted;                          // under g_mutex: what is being read, and what a change waits for
    std::condition_variable_any changed;
};
auto overlap(std::vector<Held>& list, uint64_t first, uint64_t end) { return std::find_if(list.begin(), list.end(), [&](const Held& x) { return x.first < end && x.end > first; }); }
void remove(std::vector<Held>& list, const Held& one) { list.erase(std::find_if(list.begin(), list.end(), [&](const Held& x) { return x.first == one.first && x.end == one.end && x.by == one.by; })); }
Holds& holds() { static auto* h = new Holds; return *h; }

// True when it waited: what the caller found out before may no longer be so.
bool wait_for_readers(std::unique_lock<std::shared_mutex>& lock, uint64_t first, uint64_t end) {
    Holds& h = holds();
    if (overlap(h.now, first, end) == h.now.end()) return false;
    const Held mine{first, end, std::this_thread::get_id()};
    for (const Held& x : h.now) if (x.by == mine.by && x.first < end && x.end > first) fatal("xone: memory at %llx is taken away by the function that hold_memory called to read it", static_cast<unsigned long long>(x.first));
    h.wanted.push_back(mine);
    h.changed.wait(lock, [&] { return overlap(h.now, first, end) == h.now.end(); });
    remove(h.wanted, mine);
    h.changed.notify_all();
    return true;
}

bool all_there(uint64_t first, uint64_t end) {
    for (uint64_t at = first; at < end;) {
        const auto next = regions().upper_bound(at);
        if (next != regions().begin()) {
            const Region& r = std::prev(next)->second;
            if (at < r.base + extent(r)) {
                const uint64_t stop = std::min(r.base + extent(r), end);
                if (stop > r.base + r.size) return false;
                for (uint64_t p = (at - r.base) / kPage; p < (stop - r.base + kPage - 1) / kPage; ++p) if (!r.pages[p] || !kAccess[r.pages[p] - 1]) return false;
                at = stop;
                continue;
            }
        }
        const uint64_t stop = next == regions().end() ? end : std::min(next->first, end);
        if (released().touches(at, stop)) return false;
        at = stop;
    }
    return true;
}

// Gives the host pages that hold guest pages [first, last) what those pages ask for now.
bool apply(Region& r, uint64_t first, uint64_t last, bool committing) {
    const uint64_t per = host_page() / kPage;
    uint64_t run = 0, run_pages = 0;
    uint32_t run_access = 0;
    bool run_used = false;
    const auto flush = [&] {
        if (!run_pages) return true;
        const uint64_t offset = run * host_page(), bytes = std::min(run_pages * host_page(), round_up(r.size, host_page()) - offset);
        nue_result result;
        if (!run_used) result = nue_vm_decommit(r.vm, offset, bytes);
        else {
            result = committing ? nue_vm_commit(r.vm, offset, bytes, run_access) : nue_vm_protect(r.vm, offset, bytes, run_access);
            if (committing && result == NUE_OK) result = nue_vm_protect(r.vm, offset, bytes, run_access);
        }
        run_pages = 0;
        return result == NUE_OK;
    };
    for (uint64_t h = first / per; h < (last + per - 1) / per; ++h) {
        uint32_t access = 0;
        bool used = false;
        for (uint64_t p = h * per; p < std::min<uint64_t>((h + 1) * per, r.pages.size()); ++p) if (r.pages[p]) { used = true; access |= kAccess[r.pages[p] - 1]; }
        if (run_pages && (access != run_access || used != run_used) && !flush()) return false;
        if (!run_pages) { run = h; run_access = access; run_used = used; }
        ++run_pages;
    }
    return flush();
}

bool commit(Region& r, uint64_t first, uint64_t last, int protection) {
    if (host_page() > kPage) {                              // a page that appears inside a host page already in use must read as zeros
        std::vector<uint64_t> stale;
        const uint64_t per = host_page() / kPage;
        for (uint64_t p = first; p < last; ++p) {
            if (r.pages[p]) continue;
            const uint64_t h = p / per * per;
            for (uint64_t q = h; q < std::min<uint64_t>(h + per, r.pages.size()); ++q) if (r.pages[q]) { stale.push_back(p); break; }
        }
        for (uint64_t p : stale) { nue_vm_protect(r.vm, p / per * host_page(), host_page(), NUE_VM_READ | NUE_VM_WRITE); std::memset(reinterpret_cast<void*>(r.base + p * kPage), 0, kPage); }
    }
    std::vector<uint8_t> before(r.pages.begin() + ptrdiff_t(first), r.pages.begin() + ptrdiff_t(last));
    std::fill(r.pages.begin() + ptrdiff_t(first), r.pages.begin() + ptrdiff_t(last), uint8_t(protection + 1));
    if (!apply(r, first, last, true)) { std::copy(before.begin(), before.end(), r.pages.begin() + ptrdiff_t(first)); return false; }
    return true;
}

}  // namespace

void simulate_host_page(uint64_t bytes) { g_simulated_page = bytes; }

uint64_t round_up(uint64_t value, uint64_t to) { return (value + to - 1) & ~(to - 1); }

void taken_again(const void* memory, uint64_t bytes) {
    if (!memory || !bytes) return;
    const uint64_t first = reinterpret_cast<uint64_t>(memory) & ~(kPage - 1), end = round_up(reinterpret_cast<uint64_t>(memory) + bytes, kPage);
    if (!released().perhaps(first, end)) return;            // every malloc comes by here: no lock
    std::unique_lock lock(g_mutex);
    released().remove(first, end);
}

uint64_t VirtualAlloc(uint64_t address, uint64_t size, uint32_t type, uint32_t protection) {
    const int index = protection_index(protection);
    if (index < 0 || !size || !(type & (kCommit | kReserve)) || size > 1ull << 46) return error(ERROR_INVALID_PARAMETER_);
    return changing([&](std::unique_lock<std::shared_mutex>& lock, uint32_t& why) -> uint64_t {
        if (type & kReserve || !address) {
            const uint64_t alignment = type & kFourMegabytePages ? 4ull << 20 : kGranularity;
            const uint64_t base = address & ~(kGranularity - 1);
            const uint64_t bytes = round_up(address + size - base, type & kFourMegabytePages ? 4ull << 20 : type & kLargePages ? 65536 : kPage);
            nue_vm_reserve_desc desc{};
            desc.struct_size = sizeof desc;
            desc.size = round_up(bytes, kGranularity);
            desc.alignment = alignment;
            if (address) { desc.preferred = reinterpret_cast<const void*>(base); desc.flags = NUE_VM_RESERVE_EXACT; }
            Region r;
            void* got = nullptr;
            const nue_result result = nue_vm_reserve(&desc, &r.vm, &got);
            if (result != NUE_OK) { why = address ? ERROR_INVALID_ADDRESS_ : ERROR_NOT_ENOUGH_MEMORY_; return 0; }
            r.base = reinterpret_cast<uint64_t>(got);
            r.size = bytes;
            r.protect = protection;
            r.pages.assign(bytes / kPage, 0);
            released().remove(r.base, r.base + extent(r));
            Region& stored = regions().emplace(r.base, std::move(r)).first->second;
            if (type & kCommit && !commit(stored, 0, stored.pages.size(), index)) {
                nue_vm_release(stored.vm);
                regions().erase(stored.base);
                why = ERROR_NOT_ENOUGH_MEMORY_;
                return 0;
            }
            return stored.base;
        }
        Region* r;
        do {
            r = region_of(address);
            if (!r || address + size > r->base + r->size) { why = ERROR_INVALID_ADDRESS_; return 0; }
        } while (!kAccess[index] && wait_for_readers(lock, address & ~(kPage - 1), round_up(address + size, kPage)));
        const uint64_t first = (address - r->base) / kPage;
        if (!commit(*r, first, (address + size - r->base + kPage - 1) / kPage, index)) { why = ERROR_NOT_ENOUGH_MEMORY_; return 0; }
        return r->base + first * kPage;
    });
}

Bool VirtualFree(uint64_t address, uint64_t size, uint32_t type) {
    if ((type != kDecommit && type != kRelease) || (type == kRelease && size)) return fail(ERROR_INVALID_PARAMETER_);
    return changing([&](std::unique_lock<std::shared_mutex>& lock, uint32_t& why) -> Bool {
        for (;;) {
            Region* r = region_of(address);
            if (type == kRelease) {
                if (!r || r->base != (address & ~(kPage - 1))) { why = ERROR_INVALID_ADDRESS_; return 0; }
                if (wait_for_readers(lock, r->base, r->base + r->size)) continue;
                released().add(r->base, r->base + extent(*r));      // before it goes: from then on the heap can get these addresses
                nue_vm_release(r->vm);
                regions().erase(r->base);
                return 1;
            }
            if (!r || address + size > r->base + r->size || (!size && address != r->base)) { why = ERROR_INVALID_ADDRESS_; return 0; }
            const uint64_t first = (address - r->base) / kPage, last = size ? (address + size - r->base + kPage - 1) / kPage : r->pages.size();
            if (wait_for_readers(lock, r->base + first * kPage, r->base + last * kPage)) continue;
            std::fill(r->pages.begin() + ptrdiff_t(first), r->pages.begin() + ptrdiff_t(last), uint8_t(0));
            if (apply(*r, first, last, false)) return 1;
            why = ERROR_INVALID_PARAMETER_;
            return 0;
        }
    });
}

Bool VirtualProtect(uint64_t address, uint64_t size, uint32_t protection, uint32_t* previous) {
    const int index = protection_index(protection);
    if (index < 0) return fail(ERROR_INVALID_PARAMETER_);
    if (!previous) return fail(ERROR_NOACCESS_);
    return changing([&](std::unique_lock<std::shared_mutex>& lock, uint32_t& why) -> Bool {
        Region* r;
        do {
            r = region_of(address);
            if (!r || !size || address + size > r->base + r->size) { why = ERROR_INVALID_ADDRESS_; return 0; }
        } while (!kAccess[index] && wait_for_readers(lock, address & ~(kPage - 1), round_up(address + size, kPage)));
        const uint64_t first = (address - r->base) / kPage, last = (address + size - r->base + kPage - 1) / kPage;
        for (uint64_t p = first; p < last; ++p) if (!r->pages[p]) { why = ERROR_INVALID_ADDRESS_; return 0; }
        *previous = kProtections[r->pages[first] - 1];
        std::fill(r->pages.begin() + ptrdiff_t(first), r->pages.begin() + ptrdiff_t(last), uint8_t(index + 1));
        if (apply(*r, first, last, false)) return 1;
        why = ERROR_INVALID_PARAMETER_;
        return 0;
    });
}

uint64_t VirtualQuery(uint64_t address, MemoryBasicInformation* out, uint64_t bytes) {
    if (bytes < sizeof *out) return error(ERROR_BAD_LENGTH_);
    std::shared_lock lock(g_mutex);
    *out = {};
    address &= ~(kPage - 1);
    out->base = address;
    Region* r = region_of(address);
    if (!r) {                                               // nothing of VirtualAlloc: images and stacks are not listed, and read as free
        const auto next = regions().upper_bound(address);
        out->size = (next == regions().end() ? 0x7FFFFFFF0000ull : next->first) - address;
        out->state = 0x10000;                               // MEM_FREE
        out->protect = 1;
        return sizeof *out;
    }
    uint64_t p = (address - r->base) / kPage;
    const uint8_t what = r->pages[p];
    while (p < r->pages.size() && r->pages[p] == what) ++p;
    out->allocation_base = r->base;
    out->allocation_protect = r->protect & 0xFF;
    out->size = r->base + p * kPage - address;
    out->state = what ? kCommit : kReserve;
    out->protect = what ? kProtections[what - 1] : 0;
    out->type = 0x20000;                                    // MEM_PRIVATE
    return sizeof *out;
}

// ---------------------------------------------------------------------------------------------------- heap
// One heap, the host's allocator behind it: the C runtime's malloc uses the same blocks. 16 bytes before each hold its size.
namespace { struct Header { uint64_t bytes, mark; }; constexpr uint64_t kMark = 0x4E55455F48454150ull; constexpr Handle kHeap = 0x10000; }
static_assert(sizeof(Header) == 16);
Handle GetProcessHeap() { return kHeap; }
void* HeapAlloc(Handle, uint32_t flags, uint64_t bytes) {
    if (bytes > 1ull << 46) return nullptr;
    auto* h = static_cast<Header*>(flags & 8 ? std::calloc(1, size_t(bytes + sizeof(Header))) : std::malloc(size_t(bytes + sizeof(Header))));
    if (!h) return nullptr;
    *h = {bytes, kMark};
    taken_again(h, bytes + sizeof *h);
    return h + 1;
}
uint64_t HeapSize(Handle, uint32_t, const void* block) {
    const Header* h = static_cast<const Header*>(block) - 1;
    return h->mark == kMark ? h->bytes : ~0ull;
}
Bool HeapFree(Handle, uint32_t, void* block) {
    if (!block) return 1;
    Header* h = static_cast<Header*>(block) - 1;
    if (h->mark != kMark) fatal("xone: HeapFree or free of %p, which is not a block of the heap or was freed before", block);
    h->mark = 0;
    std::free(h);
    return 1;
}
void* HeapReAlloc(Handle, uint32_t flags, void* block, uint64_t bytes) {
    const uint64_t old = HeapSize(kHeap, 0, block);
    if (old == ~0ull || bytes > 1ull << 46) return nullptr;
    if (flags & 0x10) {                                     // HEAP_REALLOC_IN_PLACE_ONLY
        if (bytes > old) return nullptr;
        (static_cast<Header*>(block) - 1)->bytes = bytes;
        return block;
    }
    auto* h = static_cast<Header*>(std::realloc(static_cast<Header*>(block) - 1, size_t(bytes + sizeof(Header))));
    if (!h) return nullptr;
    h->bytes = bytes;
    taken_again(h, bytes + sizeof *h);
    if (flags & 8 && bytes > old) std::memset(reinterpret_cast<uint8_t*>(h + 1) + old, 0, size_t(bytes - old));
    return h + 1;
}

// ---------------------------------------------------------------------------------------------------- XMem
// Attributes: bits 0-13 object type, 14-15 page size, 16-23 allocator, 24-28 alignment (its logarithm), 29-32 kind of memory. Only the alignment matters here.
// A title can put its own functions in front (XMemSetAllocationHooks); they end in the default ones for what they do not handle.
namespace { std::atomic<uint64_t> g_allocate{0}, g_release{0}; }
void* XMemAllocDefault(uint64_t bytes, uint64_t attributes) {
    const uint64_t alignment = std::max<uint64_t>(1ull << (attributes >> 24 & 31), 16);
    void* p = nue_alloc(size_t(std::max<uint64_t>(bytes, 1)), size_t(alignment));
    taken_again(p, bytes);
    return p;
}
void XMemFreeDefault(void* block, uint64_t) { nue_free(block); }
void XMemSetAllocationHooks(uint64_t allocate, uint64_t release) { g_allocate = allocate; g_release = release; }
void* XMemAlloc(X64Context& c, uint64_t bytes, uint64_t attributes) {
    if (const uint64_t hook = g_allocate) return call_guest<void*>(c, hook, bytes, attributes);
    return XMemAllocDefault(bytes, attributes);
}
void XMemFree(X64Context& c, void* block, uint64_t attributes) {
    if (const uint64_t hook = g_release) return call_guest<void>(c, hook, block, attributes);
    XMemFreeDefault(block, attributes);
}

// TITLEMEMORYSTATUS: the first field is the size the caller knows.
Bool TitleMemoryStatus(void* status) {
    struct Status { uint32_t length, reserved; uint64_t available, used, limit, legacy_used, legacy_peak, legacy_available, title_used, title_available; };
    auto* s = static_cast<Status*>(status);
    if (!s || s->length < 32) return fail(ERROR_INVALID_PARAMETER_);
    nue_vm_info vm{};
    vm.struct_size = sizeof vm;
    nue_vm_get_info(&vm);
    const uint64_t total = configuration().title_memory, used = std::min(vm.committed_bytes, total);
    Status full{s->length, 0, total - used, used, total, used, used, total - used, used, total - used};
    std::memcpy(s, &full, std::min<size_t>(s->length, sizeof full));
    return 1;
}

}  // namespace nue::legacy::xone::kernel

namespace nue::legacy::xone {
bool hold_memory(const void* memory, uint64_t bytes, const std::function<void()>& use) {
    using namespace kernel;
    const Held mine{reinterpret_cast<uint64_t>(memory), reinterpret_cast<uint64_t>(memory) + bytes, std::this_thread::get_id()};
    if (mine.end < mine.first) return false;
    {
        Holds& h = holds();
        std::unique_lock lock(g_mutex);
        // A change that waits goes first, or readers that take turns would keep it waiting. Not before who reads already: the change waits for them.
        if (std::none_of(h.now.begin(), h.now.end(), [&](const Held& x) { return x.by == mine.by; })) h.changed.wait(lock, [&] { return overlap(h.wanted, mine.first, mine.end) == h.wanted.end(); });
        if (!all_there(mine.first, mine.end)) return false;
        h.now.push_back(mine);
    }
    struct End {
        const Held& mine;
        ~End() {
            Holds& h = holds();
            std::unique_lock lock(g_mutex);
            remove(h.now, mine);
            if (!h.wanted.empty()) h.changed.notify_all();
        }
    } end{mine};
    use();
    return true;
}
}  // namespace nue::legacy::xone
