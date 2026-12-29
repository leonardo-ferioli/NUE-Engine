// Windows 10 1803 and later: the window is made of placeholders, which are addresses that private memory or views of a section can take the place of, in any number of pages. The
// section is backed by the page file and reserved only (SEC_RESERVE): a page of it is charged when it is mapped for the first time, and then stays.
//
// A view leaves as a whole. To take away a part of one, it is unmapped and what remains is mapped again, and for that moment those pages are gone too. So a view is never larger than
// 2 MiB, disturbs() says which others go along, and a thread of the title that touches one of them just then waits in an exception handler until it is back.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "memory/host.hpp"

#include "nue_legacy/x64/dispatch.hpp"

#include <atomic>
#include <iterator>
#include <map>

#include <windows.h>

namespace nue::legacy::ps4::memory {
namespace {

constexpr uint64_t kLargestView = 2ull << 20;
constexpr DWORD kSplit = MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER, kJoin = MEM_RELEASE | MEM_COALESCE_PLACEHOLDERS;

struct Functions {                                                      // not in every Windows that the engine runs on
    PVOID(WINAPI* alloc)(HANDLE, PVOID, SIZE_T, ULONG, ULONG, MEM_EXTENDED_PARAMETER*, ULONG) = nullptr;
    PVOID(WINAPI* map)(HANDLE, HANDLE, PVOID, ULONG64, SIZE_T, ULONG, ULONG, MEM_EXTENDED_PARAMETER*, ULONG) = nullptr;
    BOOL(WINAPI* unmap)(HANDLE, PVOID, ULONG) = nullptr;
};
template <typename F> void find(HMODULE library, const char* name, F& function) { function = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(library, name))); }
const Functions& functions() {
    static const Functions found = [] {
        Functions f;
        if (const HMODULE library = GetModuleHandleW(L"kernelbase.dll")) {
            find(library, "VirtualAlloc2", f.alloc);
            find(library, "MapViewOfFile3", f.map);
            find(library, "UnmapViewOfFile2", f.unmap);
        }
        return f;
    }();
    return found;
}

void* pointer(uint64_t address) { return reinterpret_cast<void*>(static_cast<uintptr_t>(address)); }
DWORD host_bits(Access a) { return a == Access::ReadWrite ? PAGE_READWRITE : a == Access::Read ? PAGE_READONLY : PAGE_NOACCESS; }

class PlaceholderMemory;
std::atomic<PlaceholderMemory*> g_live[16];                             // for the exception handler: one for a title, and a few in the tests

class PlaceholderMemory final : public HostMemory {
public:
    PlaceholderMemory(HANDLE section, const PageTable& pages, std::mutex& change) : section_(section), pages_(pages), change_(change) {
        for (auto& place : g_live) { PlaceholderMemory* none = nullptr; if (place.compare_exchange_strong(none, this)) return; }
        x64::fatal("ps4: too many windows of memory in one process");
    }
    ~PlaceholderMemory() override {
        for (auto& place : g_live) { PlaceholderMemory* self = this; place.compare_exchange_strong(self, nullptr); }
        for (const auto& [address, block] : blocks_) {
            if (block.kind == Kind::View) { functions().unmap(GetCurrentProcess(), pointer(address), 0); continue; }
            if (block.kind == Kind::Private) VirtualFree(pointer(address), SIZE_T(block.size), kSplit);
            VirtualFree(pointer(address), 0, MEM_RELEASE);
        }
        CloseHandle(section_);
    }

    bool aliases() const override { return true; }
    uint64_t grain() const override { return 65536; }
    bool add_piece(uint64_t address, uint64_t size) override {
        if (!functions().alloc(GetCurrentProcess(), pointer(address), SIZE_T(size), MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0)) return false;
        blocks_[address] = {size, 0, Kind::Nothing};
        return true;
    }

    bool commit(uint64_t address, uint64_t size, Access access) override {
        for (uint64_t at = address; at < address + size;) {
            const auto place = placeholder(at, address + size);
            if (place == blocks_.end() ||
                !functions().alloc(GetCurrentProcess(), pointer(at), SIZE_T(place->second.size), MEM_RESERVE | MEM_COMMIT | MEM_REPLACE_PLACEHOLDER, host_bits(access), nullptr, 0)) {
                if (at > address) clear(address, at - address);
                return false;
            }
            place->second.kind = Kind::Private;
            at += place->second.size;
        }
        return true;
    }
    bool map(uint64_t address, uint64_t size, uint64_t offset, Access access) override {
        if (!clear(address, size)) x64::fatal("ps4: Windows does not make room at %llx (error %lu)", static_cast<unsigned long long>(address), GetLastError());
        for (uint64_t at = address; at < address + size;) {
            const auto place = placeholder(at, std::min(address + size, (at / kLargestView + 1) * kLargestView));
            if (place == blocks_.end() || !show(at, place->second.size, offset + (at - address))) {
                if (at > address) clear(address, at - address);
                return false;
            }
            place->second.kind = Kind::View;
            place->second.offset = offset + (at - address);
            at += place->second.size;
        }
        if (access != Access::ReadWrite && !protect(address, size, access)) { clear(address, size); return false; }
        return true;
    }
    bool protect(uint64_t address, uint64_t size, Access access) override {
        const uint64_t end = address + size;
        for (auto it = block_at(address); it != blocks_.end() && it->first < end; ++it) {          // one call cannot go over several of them
            const uint64_t first = std::max(address, it->first), last = std::min(end, it->first + it->second.size);
            DWORD before = 0;
            if (it->second.kind != Kind::Nothing && !VirtualProtect(pointer(first), SIZE_T(last - first), host_bits(access), &before)) return false;
        }
        return true;
    }
    bool clear(uint64_t address, uint64_t size) override {
        const uint64_t end = address + size;
        if (!cut(address) || !cut(end)) return false;
        moves_.fetch_add(1);
        for (auto it = blocks_.find(address); it != blocks_.end() && it->first < end; ++it) {
            if (it->second.kind == Kind::Nothing) continue;
            const BOOL gone = it->second.kind == Kind::View ? functions().unmap(GetCurrentProcess(), pointer(it->first), MEM_PRESERVE_PLACEHOLDER)
                                                           : VirtualFree(pointer(it->first), SIZE_T(it->second.size), kSplit);
            if (!gone) x64::fatal("ps4: Windows does not give back the memory at %llx (error %lu)", static_cast<unsigned long long>(it->first), GetLastError());
            it->second.kind = Kind::Nothing;
        }
        join(address, end);
        return true;
    }
    Range disturbs(uint64_t first, uint64_t end) const override {
        Range all{first, end};
        const auto left = block_at(first), right = block_at(end);
        if (left != blocks_.end() && left->second.kind == Kind::View) all.first = left->first;
        if (right != blocks_.end() && right->second.kind == Kind::View && right->first < end) all.end = right->first + right->second.size;
        return all;
    }

    // A thread could not read (or write) here. True: it should try again, because the page was only gone while its neighbours went.
    bool comes_back(uint64_t address, bool write) {
        if (!(pages_.at(address) & kThere)) return false;
        std::lock_guard lock(change_);                                  // whoever is at it has ended, and nobody begins before `moves_` is read
        const uint8_t state = pages_.at(address);
        const Access access = access_of(state);
        if (!(state & kThere) || access == Access::None || (write && access != Access::ReadWrite)) return false;
        thread_local struct { uint64_t address = 0, moves = 0; } last;  // twice at one place with nothing moved in between: that is not the reason
        const uint64_t moves = moves_.load();
        if (last.address == address && last.moves == moves) return false;
        last = {address, moves};
        return true;
    }

private:
    enum class Kind : uint8_t { Nothing, Private, View };
    struct Block { uint64_t size = 0, offset = 0; Kind kind = Kind::Nothing; };
    using Blocks = std::map<uint64_t, Block>;                           // every address of every piece, in the parts that Windows knows them by. A private one may be more parts here

    Blocks::iterator block_at(uint64_t address) {
        auto it = blocks_.upper_bound(address);
        if (it == blocks_.begin()) return blocks_.end();
        --it;
        return address < it->first + it->second.size ? it : blocks_.end();
    }
    Blocks::const_iterator block_at(uint64_t address) const { return const_cast<PlaceholderMemory*>(this)->block_at(address); }

    bool show(uint64_t address, uint64_t size, uint64_t offset) {
        if (!functions().map(section_, GetCurrentProcess(), pointer(address), offset, SIZE_T(size), MEM_REPLACE_PLACEHOLDER, PAGE_READWRITE, nullptr, 0)) return false;
        if (VirtualAlloc(pointer(address), SIZE_T(size), MEM_COMMIT, PAGE_READWRITE)) return true;          // the pages of the section, for all views at once
        functions().unmap(GetCurrentProcess(), pointer(address), MEM_PRESERVE_PLACEHOLDER);
        return false;
    }
    void show_again(uint64_t address, const Block& view) {
        if (!show(address, view.size, view.offset))
            x64::fatal("ps4: Windows does not show again the physical memory at %llx, whose neighbour was unmapped (error %lu)", static_cast<unsigned long long>(address), GetLastError());
        const uint64_t end = address + view.size;
        const auto access = [](uint8_t state) { return access_of(state); };
        for (uint64_t at = address; at < end;) {
            const uint64_t stop = pages_.run(at, end, access);
            DWORD before = 0;
            const Access now = access(pages_.at(at));
            if (now != Access::ReadWrite) VirtualProtect(pointer(at), SIZE_T(stop - at), host_bits(now), &before);
            at = stop;
        }
    }
    bool cut(uint64_t at) {                                             // no block goes over this address
        const auto it = block_at(at);
        if (it == blocks_.end() || it->first == at) return true;
        const uint64_t first = it->first;
        Block &left = it->second, right = left;
        right.size -= at - first;
        right.offset += at - first;
        if (left.kind == Kind::View) {
            moves_.fetch_add(1);
            if (!functions().unmap(GetCurrentProcess(), pointer(first), MEM_PRESERVE_PLACEHOLDER)) return false;
        }
        const bool split = left.kind == Kind::Private || VirtualFree(pointer(first), SIZE_T(at - first), kSplit);         // Windows cuts private memory itself, when a part goes
        if (split) { left.size = at - first; blocks_[at] = right; }
        if (left.kind == Kind::View) {
            show_again(first, left);
            if (split) show_again(at, right);
        }
        return split;
    }
    Blocks::iterator placeholder(uint64_t at, uint64_t end) {           // one that begins at `at` and does not go beyond `end`
        if (!cut(at) || !cut(end)) return blocks_.end();
        const auto it = blocks_.find(at);
        return it != blocks_.end() && it->second.kind == Kind::Nothing ? it : blocks_.end();
    }
    void join(uint64_t first, uint64_t end) {                           // placeholders side by side become one; if Windows does not want to, they stay as they are
        auto from = blocks_.find(first);
        if (from == blocks_.end()) return;
        for (; from != blocks_.begin(); --from) {
            const auto before = std::prev(from);
            if (before->second.kind != Kind::Nothing || before->first + before->second.size != from->first) break;
        }
        uint64_t stop = from->first;
        auto to = from;
        unsigned count = 0;
        for (; to != blocks_.end() && to->first == stop && to->second.kind == Kind::Nothing; ++to, ++count) stop += to->second.size;
        if (count < 2 || stop < end || !VirtualFree(pointer(from->first), SIZE_T(stop - from->first), kJoin)) return;
        from->second.size = stop - from->first;
        blocks_.erase(std::next(from), to);
    }

    const HANDLE section_;
    const PageTable& pages_;
    std::mutex& change_;
    Blocks blocks_;
    std::atomic<uint64_t> moves_{1};
};

LONG CALLBACK on_exception(EXCEPTION_POINTERS* e) {
    const EXCEPTION_RECORD& r = *e->ExceptionRecord;
    if (r.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r.NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    if (r.ExceptionInformation[0] > 1 || r.ExceptionInformation[1] >= kGpuAddressLimit) return EXCEPTION_CONTINUE_SEARCH;
    for (auto& place : g_live) {
        PlaceholderMemory* memory = place.load();
        if (memory && memory->comes_back(r.ExceptionInformation[1], r.ExceptionInformation[0] == 1)) return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// The functions can be there and not do all that is needed (an early Windows 10, a Wine): once through everything, somewhere. 0: it all works, else the step that does not.
int first_failure(HANDLE section) {
    const Functions& f = functions();
    const HANDLE process = GetCurrentProcess();
    auto* at = static_cast<uint8_t*>(f.alloc(process, nullptr, 4 * kPage, MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, nullptr, 0));
    if (!at) return 1;
    if (!VirtualFree(at, kPage, kSplit)) return 2;
    if (f.map(section, process, at, kPage, kPage, MEM_REPLACE_PLACEHOLDER, PAGE_READWRITE, nullptr, 0) != at) return 3;         // no multiple of 64 KiB
    if (!VirtualAlloc(at, kPage, MEM_COMMIT, PAGE_READWRITE)) return 4;
    DWORD before = 0;
    if (!VirtualProtect(at, kPage, PAGE_NOACCESS, &before) || !VirtualProtect(at, kPage, PAGE_READONLY, &before)) return 5;
    if (at[kPage - 1] != 0) return 6;
    if (!f.unmap(process, at, MEM_PRESERVE_PLACEHOLDER)) return 7;
    if (f.alloc(process, at + kPage, 3 * kPage, MEM_RESERVE | MEM_COMMIT | MEM_REPLACE_PLACEHOLDER, PAGE_READWRITE, nullptr, 0) != at + kPage) return 8;
    at[kPage] = 1;
    if (!VirtualFree(at + 2 * kPage, kPage, kSplit)) return 9;          // out of the middle of private memory
    if (at[kPage] != 1 || !VirtualFree(at + kPage, kPage, kSplit) || !VirtualFree(at + 3 * kPage, kPage, kSplit)) return 10;
    if (!VirtualFree(at, 4 * kPage, kJoin)) return 11;
    return VirtualFree(at, 0, MEM_RELEASE) ? 0 : 12;
}

}  // namespace

std::unique_ptr<HostMemory> make_shared_memory(uint64_t physical_bytes, const PageTable& pages, std::mutex& change, std::string* why) {
    const Functions& f = functions();
    if (!f.alloc || !f.map || !f.unmap) { if (why) *why = "this Windows is older than 10 version 1803 and has no placeholders"; return nullptr; }
    physical_bytes = std::max<uint64_t>(physical_bytes, 65536);
    const HANDLE section = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE, DWORD(physical_bytes >> 32), DWORD(physical_bytes & 0xFFFFFFFFu), nullptr);
    if (!section) { if (why) *why = "CreateFileMapping: error " + std::to_string(GetLastError()); return nullptr; }
    if (const int step = first_failure(section)) {
        if (why) *why = "placeholders do not work here: step " + std::to_string(step) + ", error " + std::to_string(GetLastError());
        CloseHandle(section);
        return nullptr;
    }
    static const PVOID handler = AddVectoredExceptionHandler(1, &on_exception);
    if (!handler) { if (why) *why = "AddVectoredExceptionHandler failed"; CloseHandle(section); return nullptr; }
    return std::make_unique<PlaceholderMemory>(section, pages, change);
}

std::vector<Range> free_host_ranges(uint64_t from, uint64_t to) {
    RangeSet found;
    MEMORY_BASIC_INFORMATION m{};
    for (uint64_t at = from; at < to && VirtualQuery(pointer(at), &m, sizeof m) == sizeof m; at = reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize)
        if (m.State == MEM_FREE) found.add(at, reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize);
    return found.parts(from, to);
}

HostSpace host_space() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return {reinterpret_cast<uint64_t>(info.lpMaximumApplicationAddress) + 1, false};
}

}  // namespace nue::legacy::ps4::memory
#endif
