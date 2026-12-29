// One window of memory: the address space a title lives in (space.cpp has the one of the process; the tests make small ones of their own).
//
// A change of pages goes like this. Under the lock: wait until nobody else is changing these pages, look whether it can be done, and if somebody could read what will not be
// readable afterwards, take it away: forbid new readers, let those that are there finish (without the lock: other pages go on changing meanwhile), then ask the host.
#pragma once
#include "memory/holds.hpp"
#include "memory/host.hpp"
#include "memory/pages.hpp"
#include "memory/ranges.hpp"
#include "nue_legacy/ps4/bridge/memory.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace nue::legacy::ps4::memory {

bool host_page_fits(uint32_t bytes, std::string* error);                // the host's page has to divide the console's
// Where all of the process's address space is below 1 TiB (iOS, Android with 39 bits): the largest gap, less what the process needs for itself if the other gaps are too small for
// that, on the side where the host looks first.
Range place_among_others(const std::vector<Range>& gaps, bool from_the_top);

class Window {
public:
    Window();
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool create(const SpaceConfig& config, std::string* error);         // placement.cpp. Once; after that it answers true and changes nothing
    const Space& space() const { return space_; }
    std::vector<AddressRange> missing() const;

    uint64_t reserve(uint64_t hint, uint64_t size, uint64_t alignment, bool exact);
    void release(uint64_t address, uint64_t size);
    bool is_free(uint64_t address, uint64_t size);

    bool commit(uint64_t address, uint64_t size, uint32_t protection);
    bool protect(uint64_t address, uint64_t size, uint32_t protection);
    bool decommit(uint64_t address, uint64_t size);
    bool map(uint64_t address, uint64_t size, uint64_t offset, uint32_t protection);
    bool unmap(uint64_t address, uint64_t size);

    bool hold(const void* memory, uint64_t bytes, const std::function<void()>& use);

    // A change that needs other pages gone for a moment (HostMemory::disturbs) lets their readers finish, but not longer than this: then they wait in the host's exception
    // handler, as the title's own threads do.
    static constexpr std::chrono::milliseconds kPatience{50};

private:
    struct Change;

    const RangeSet& pieces() const { return *pieces_.load(std::memory_order_acquire); }
    void set_pieces(RangeSet pieces);
    // placement.cpp
    void place(const SpaceConfig& config, uint64_t budget);
    uint64_t take(uint64_t first, uint64_t end, uint64_t budget);
    bool take_exactly(uint64_t first, uint64_t end);
    bool take_from_host(const Range& gap);

    bool reserved(uint64_t first, uint64_t end) const { return pieces().contains(first, end) && !free_.touches(first, end); }
    void take_away(Change& c, bool whole);
    void want(Change& c, const Range& all);
    bool clear(Change& c);
    void put_back(uint64_t first, uint64_t end);
    bool set_access(uint64_t first, uint64_t end, Access access);
    bool hold_slowly(uint64_t first, uint64_t end, const std::function<void()>& use);

    // under the lock, except the table of pages and the pieces, which can be read without it
    mutable std::mutex mutex_;
    std::condition_variable changed_;                                   // a change ended
    PageTable pages_;
    std::unique_ptr<HostMemory> host_;
    Space space_;
    std::vector<Range> missing_;
    std::vector<std::unique_ptr<const RangeSet>> all_pieces_;           // the last is the one that counts; there is a new one when a fixed address made the window larger
    std::atomic<const RangeSet*> pieces_;
    RangeSet free_;                                                     // of the pieces, what is not reserved
    RangeSet busy_;                                                     // pages whose change waits for readers: nobody else changes them
    std::vector<Range> wanted_;                                         // pages that will be gone for a moment, with a change that waits for their readers or is doing it
    std::atomic<int> moving_{0};                                        // how many ranges are in wanted_: a reader looks here
    Holds holds_;
};

}  // namespace nue::legacy::ps4::memory
