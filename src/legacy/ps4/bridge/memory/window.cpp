#include "memory/window.hpp"

#include "nue/core.h"
#include "nue_legacy/x64/dispatch.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::ps4::memory {
namespace {

bool whole_pages(uint64_t address, uint64_t size) { return size && !((address | size) & (kPage - 1)) && address <= kGpuAddressLimit && size <= kGpuAddressLimit - address; }
unsigned long long hex(uint64_t v) { return v; }

}  // namespace

// The change of the pages [first, end). It has the lock from its beginning to its end, except while it waits for readers: then busy_ keeps the others off these pages.
struct Window::Change {
    Window& w;
    const uint64_t first, end;
    std::unique_lock<std::mutex> lock;
    Range wanted{};                                                     // its entry in wanted_, or empty

    Change(Window& window, uint64_t address, uint64_t size) : w(window), first(address), end(address + size), lock(window.mutex_) {
        w.changed_.wait(lock, [&] { return !w.busy_.touches(first, end); });
    }
    ~Change() {
        if (wanted.end) w.want(*this, {});
        w.changed_.notify_all();
    }
    Change(const Change&) = delete;
    Change& operator=(const Change&) = delete;
};

Window::Window() { set_pieces({}); }
Window::~Window() = default;

void Window::set_pieces(RangeSet pieces) {
    all_pieces_.push_back(std::make_unique<const RangeSet>(std::move(pieces)));
    pieces_.store(all_pieces_.back().get(), std::memory_order_release);
}

std::vector<AddressRange> Window::missing() const {
    std::lock_guard lock(mutex_);
    std::vector<AddressRange> out;
    for (const Range& r : missing_) out.push_back({r.first, r.size()});
    return out;
}

// ---------------------------------------------------------------------------------------------------- address space

uint64_t Window::reserve(uint64_t hint, uint64_t size, uint64_t alignment, bool exact) {
    if (!whole_pages(exact ? hint : 0, size)) return 0;
    std::lock_guard lock(mutex_);
    if (!space_.size) return 0;
    uint64_t at = hint;
    if (exact) {
        if (!hint) return 0;
        if (!free_.contains(hint, hint + size)) {
            const std::vector<Range> ours = pieces().parts(hint, hint + size), gaps = pieces().gaps(hint, hint + size);
            for (const Range& r : ours) if (!free_.contains(r.first, r.end)) return 0;
            for (const Range& gap : gaps) if (!take_from_host(gap)) return 0;          // the program's own address, or where a thread of the host used to have its stack
        }
    } else {
        alignment = std::max(alignment, kPage);
        at = free_.fit(hint, size, alignment);
        if (at == ~0ull && hint) at = free_.fit(0, size, alignment);
        if (at == ~0ull) return 0;
    }
    free_.remove(at, at + size);
    return at;
}
bool Window::is_free(uint64_t address, uint64_t size) {
    if (!whole_pages(address, size) || !address) return false;
    std::lock_guard lock(mutex_);
    if (!space_.size) return false;
    if (free_.contains(address, address + size)) return true;
    for (const Range& r : pieces().parts(address, address + size)) if (!free_.contains(r.first, r.end)) return false;
    for (const Range& gap : pieces().gaps(address, address + size)) {
        const std::vector<Range> there = free_host_ranges(gap.first, gap.end);
        if (there.size() != 1 || there[0].first != gap.first || there[0].end != gap.end) return false;
    }
    return true;
}
void Window::release(uint64_t address, uint64_t size) {
    if (!whole_pages(address, size)) return;
    Change c(*this, address, size);
    if (!pieces().contains(c.first, c.end)) { NUE_LOGE("ps4", "%llx, %llu KiB, was given back and is not of the title's memory", hex(address), hex(size >> 10)); return; }
    if (clear(c)) free_.add(c.first, c.end);
}

// ---------------------------------------------------------------------------------------------------- taking away

void Window::want(Change& c, const Range& all) {                        // says which pages go for a moment with the change; empty: none any more
    if (c.wanted.end) {
        wanted_.erase(std::find_if(wanted_.begin(), wanted_.end(), [&](const Range& r) { return r.first == c.wanted.first && r.end == c.wanted.end; }));
        if (!all.end) moving_.fetch_sub(1, std::memory_order_release);
    } else if (all.end) moving_.fetch_add(1, std::memory_order_relaxed);
    if (all.end) wanted_.push_back(all);
    c.wanted = all;
}

// Afterwards nobody reads these pages, and nobody can begin to until the change is over. `whole`: they go, and with them for a moment what the host cannot leave alone; else
// only their protection changes.
void Window::take_away(Change& c, bool whole) {
    if (holds_.mine(c.first, c.end)) x64::fatal("ps4: memory at %llx is taken away by the function that hold_memory called to read it", hex(c.first));
    pages_.change(c.first, c.end, [](uint8_t s) { return uint8_t(s & ~kMayRead); });
    Holds::Clock::time_point limit{};
    for (;;) {
        const Range all = whole ? host_->disturbs(c.first, c.end) : Range{c.first, c.end};
        const bool more = all.first < c.first || all.end > c.end;
        if (more) want(c, all);
        std::atomic_thread_fence(std::memory_order_seq_cst);
        const bool read = holds_.others(c.first, c.end);
        if (!read) {
            if (!more || !holds_.others(all.first, all.end)) return;
            if (limit == Holds::Clock::time_point{}) limit = Holds::Clock::now() + kPatience;
            else if (Holds::Clock::now() >= limit) return;
        }
        busy_.add(c.first, c.end);
        c.lock.unlock();
        if (read) holds_.wait(c.first, c.end); else holds_.wait_until(all.first, all.end, limit);
        c.lock.lock();
        busy_.remove(c.first, c.end);
    }
}

// The host refused a change: the pages are what they were.
void Window::put_back(uint64_t first, uint64_t end) {
    const auto access = [](uint8_t s) { return s & kThere ? int(access_of(s)) : -1; };
    for (uint64_t at = first; at < end;) {
        const uint64_t stop = pages_.run(at, end, access);
        if (const int a = access(pages_.at(at)); a >= 0) host_->protect(at, stop - at, Access(a));
        at = stop;
    }
    pages_.change(first, end, [](uint8_t s) { return s & kThere ? uint8_t((s & kShown) | state_of(s & kProtectionBits)) : s; });
}

bool Window::clear(Change& c) {
    if (!pages_.any(c.first, c.end, kThere)) return true;
    take_away(c, true);
    if (host_->clear(c.first, c.end - c.first)) { pages_.fill(c.first, c.end, 0); return true; }
    put_back(c.first, c.end);
    NUE_LOGE("ps4", "the host does not take back the memory at %llx, %llu KiB", hex(c.first), hex((c.end - c.first) >> 10));
    return false;
}

// ---------------------------------------------------------------------------------------------------- pages

bool Window::set_access(uint64_t first, uint64_t end, Access access) {  // of pages that are there; those that have it already are left alone
    const auto same = [access](uint8_t s) { return access_of(s) == access; };
    for (uint64_t at = first; at < end;) {
        const uint64_t stop = pages_.run(at, end, same);
        if (!same(pages_.at(at)) && !host_->protect(at, stop - at, access)) return false;
        at = stop;
    }
    return true;
}

bool Window::commit(uint64_t address, uint64_t size, uint32_t protection) {
    if (!whole_pages(address, size)) return false;
    Change c(*this, address, size);
    if (!reserved(c.first, c.end)) return false;
    const Access access = access_of(protection);
    const auto there = [](uint8_t s) { return (s & kThere) != 0; };
    std::vector<Range> fresh, old;
    for (uint64_t at = c.first; at < c.end;) {
        const uint64_t stop = pages_.run(at, c.end, there);
        (there(pages_.at(at)) ? old : fresh).push_back({at, stop});
        at = stop;
    }
    if (access == Access::None && pages_.any(c.first, c.end, kMayRead)) take_away(c, false);
    bool good = true;
    size_t made = 0;
    for (; good && made < fresh.size(); ++made) good = host_->commit(fresh[made].first, fresh[made].size(), access);
    for (size_t i = 0; good && i < old.size(); ++i) good = set_access(old[i].first, old[i].end, access);
    if (!good) {
        for (size_t i = 0; i < made; ++i) host_->clear(fresh[i].first, fresh[i].size());
        put_back(c.first, c.end);
        NUE_LOGE("ps4", "the host has no memory for %llu KiB at %llx", hex(size >> 10), hex(address));
        return false;
    }
    const uint8_t state = state_of(protection);
    pages_.change(c.first, c.end, [state](uint8_t s) { return uint8_t(state | (s & kShown)); });
    return true;
}
bool Window::protect(uint64_t address, uint64_t size, uint32_t protection) {
    if (!whole_pages(address, size)) return false;
    Change c(*this, address, size);
    if (!pages_.all(c.first, c.end, kThere)) return false;
    const Access access = access_of(protection);
    if (access == Access::None && pages_.any(c.first, c.end, kMayRead)) take_away(c, false);
    if (!set_access(c.first, c.end, access)) {
        put_back(c.first, c.end);
        NUE_LOGE("ps4", "the host does not change the protection of %llu KiB at %llx", hex(size >> 10), hex(address));
        return false;
    }
    const uint8_t state = state_of(protection);
    pages_.change(c.first, c.end, [state](uint8_t s) { return uint8_t(state | (s & kShown)); });
    return true;
}
bool Window::decommit(uint64_t address, uint64_t size) {
    if (!whole_pages(address, size)) return false;
    Change c(*this, address, size);
    return pieces().contains(c.first, c.end) && clear(c);
}

bool Window::map(uint64_t address, uint64_t size, uint64_t offset, uint32_t protection) {
    if (!whole_pages(address, size) || offset % kPage) return false;
    Change c(*this, address, size);
    if (offset > space_.physical_bytes || size > space_.physical_bytes - offset || !reserved(c.first, c.end) || !host_->can_show(address, size, offset)) return false;
    if (pages_.any(c.first, c.end, kThere)) take_away(c, true);
    const bool good = host_->map(address, size, offset, access_of(protection));
    pages_.fill(c.first, c.end, good ? uint8_t(state_of(protection) | kShown) : uint8_t(0));
    if (!good) NUE_LOGE("ps4", "the host does not show %llu KiB of physical memory at %llx", hex(size >> 10), hex(address));
    return good;
}
bool Window::unmap(uint64_t address, uint64_t size) {
    if (!whole_pages(address, size)) return false;
    Change c(*this, address, size);
    return pages_.all(c.first, c.end, kThere | kShown) && clear(c);
}

// ---------------------------------------------------------------------------------------------------- reading from outside

bool Window::hold(const void* memory, uint64_t bytes, const std::function<void()>& use) {
    const uint64_t address = reinterpret_cast<uint64_t>(memory);
    if (bytes > ~0ull - address) return false;
    if (!bytes || address >= kGpuAddressLimit) { use(); return true; }  // the host's own memory is above
    const uint64_t first = address & ~(kPage - 1), end = (std::min(address + bytes, kGpuAddressLimit) + kPage - 1) & ~(kPage - 1);
    {
        const Holding holding(holds_, first, end);
        if (!moving_.load(std::memory_order_acquire) && pages_.all(first, end, kMayRead)) { use(); return true; }
    }
    return hold_slowly(first, end, use);
}

// Something of it is not the title's, is not readable, or is about to change. Whoever holds nothing waits for the end of the change, so that readers who take turns do not keep
// it waiting for ever; whoever holds something cannot, because the change may be waiting for that.
bool Window::hold_slowly(uint64_t first, uint64_t end, const std::function<void()>& use) {
    if (!pieces().touches(first, end)) { use(); return true; }
    std::unique_lock lock(mutex_);
    enum class Look { Yes, No, Leaving };
    const auto look = [&] {
        for (const Range& r : wanted_) if (r.first < end && r.end > first && !Holds::depth()) return Look::Leaving;
        Look result = Look::Yes;
        for (const Range& r : pieces().parts(first, end)) {
            for (uint64_t at = r.first; at < r.end; at += kPage) {
                const uint8_t state = pages_.at(at);
                if (state & kMayRead) continue;
                if (!leaving(state)) return Look::No;
                result = Look::Leaving;
            }
        }
        return result;
    };
    Look now = look();
    while (now == Look::Leaving && !Holds::depth()) { changed_.wait(lock); now = look(); }
    if (now != Look::Yes) return false;
    const Holding holding(holds_, first, end);                          // with the lock: whoever wants to take it away sees it
    lock.unlock();
    use();
    return true;
}

}  // namespace nue::legacy::ps4::memory
