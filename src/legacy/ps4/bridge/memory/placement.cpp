// Where the window is in the process's address space.
#include "memory/window.hpp"

#include "nue/core.h"
#include "nue/vm.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace nue::legacy::ps4::memory {
namespace {

constexpr uint64_t kMiB = 1ull << 20, kGiB = 1ull << 30;
constexpr uint64_t kLowArea = 0x200000000ull;                           // where the console puts what a title maps without an address
constexpr uint64_t kSmallestPiece = 16 * kMiB;                          // less is not worth a piece; a title that insists on such an address gets it when it asks
constexpr uint64_t kSmallestWindow = kGiB;
constexpr uint64_t kProcessRoom = 64 * kGiB;                            // for the process itself, where its own addresses are among those of the window

uint64_t up(uint64_t v, uint64_t to) { return (v + to - 1) / to * to; }
uint64_t down(uint64_t v, uint64_t to) { return v / to * to; }
unsigned long long hex(uint64_t v) { return v; }
void say(std::string* error, const char* text) { if (error) *error = text; }

}  // namespace

bool host_page_fits(uint32_t bytes, std::string* error) {
    if (bytes && kPage % bytes == 0) return true;
    char text[256];
    std::snprintf(text, sizeof text, "ps4: the memory pages of this system have %u KiB. A title maps and protects its memory in pages of 16 KiB, which such a system cannot do: "
                  "it needs a kernel with pages of 4 or 16 KiB", bytes >> 10);
    say(error, text);
    return false;
}

Range place_among_others(const std::vector<Range>& gaps, bool from_the_top) {
    Range best;
    uint64_t others = 0;
    for (const Range& gap : gaps) {
        others += std::min(gap.size(), best.size());
        if (gap.size() > best.size()) best = gap;
    }
    const uint64_t room = others < kProcessRoom ? std::min(kProcessRoom - others, best.size() / 4) : 0;
    if (from_the_top) best.end -= room; else best.first += room;
    return best;
}

bool Window::take_exactly(uint64_t first, uint64_t end) {
    if (first >= end || !host_->add_piece(first, end - first)) return false;
    RangeSet all = pieces();
    all.add(first, end);
    set_pieces(std::move(all));
    free_.add(first, end);
    return true;
}

// As much of [first, end) as the host gives, up to `budget` bytes. It is free as far as anybody knows; but another thread can take something in between, and macOS on ARM
// has a large range that it calls free and gives to nobody.
uint64_t Window::take(uint64_t first, uint64_t end, uint64_t budget) {
    first = up(first, host_->grain());
    end = down(end, host_->grain());
    if (first < end && end - first > budget) end = down(first + budget, host_->grain());
    if (first >= end) return 0;
    if (take_exactly(first, end)) return end - first;
    if (end - first < 2 * kGiB) return 0;
    const uint64_t middle = down(first + (end - first) / 2, kGiB), left = take(first, middle, budget);
    return left + take(middle, end, budget - left);
}

bool Window::take_from_host(const Range& gap) {                         // for an address that a title insists on
    const uint64_t first = down(gap.first, host_->grain()), end = up(gap.end, host_->grain());
    return end <= kGpuAddressLimit && !pieces().touches(first, end) && take_exactly(first, end);
}

void Window::place(const SpaceConfig& config, uint64_t budget) {
    if (config.base) {
        uint64_t end = config.base + up(config.size, kPage);
        if (!config.size) {
            const std::vector<Range> gaps = free_host_ranges(config.base, kGpuAddressLimit);
            end = !gaps.empty() && gaps[0].first == config.base ? down(gaps[0].end, host_->grain()) : config.base;
        }
        take_exactly(config.base, end);
        return;
    }
    if (config.size) {
        const uint64_t size = up(config.size, kPage);
        for (const Range& area : {Range{kUserArea, kGpuAddressLimit}, Range{kLowArea, kUserArea}, Range{64 * kMiB, kLowArea}}) {
            for (const Range& gap : free_host_ranges(area.first, area.end)) {
                const uint64_t at = up(gap.first, host_->grain());
                if (at < gap.end && gap.end - at >= size && take_exactly(at, at + size)) return;
            }
        }
        return;
    }
    const HostSpace space = host_space();
    if (space.end > kGpuAddressLimit) {                                 // the process has room above
        for (const Range& gap : free_host_ranges(kLowArea, kUserAreaEnd)) if (gap.size() >= kSmallestPiece) budget -= take(gap.first, gap.end, budget);
        return;
    }
    const Range best = place_among_others(free_host_ranges(1ull << 32, space.end), space.from_the_top);
    take(best.first, best.end, budget);
}

bool Window::create(const SpaceConfig& config, std::string* error) {
    std::lock_guard lock(mutex_);
    if (space_.size) return true;
    nue_vm_info info{};
    info.struct_size = sizeof info;
    nue_vm_get_info(&info);
    if (!host_page_fits(info.page_size, error)) return false;
    const uint64_t grain = std::max<uint64_t>(info.granularity, kPage);
    if (config.base % grain || config.base >= kGpuAddressLimit || config.size > kGpuAddressLimit - config.base) {
        char text[200];
        std::snprintf(text, sizeof text, "ps4: a window at %llx with %llu bytes cannot be: it begins at a multiple of %llu KiB and ends at 1 TiB or before", hex(config.base),
                      hex(config.size), hex(grain >> 10));
        say(error, text);
        return false;
    }
    const uint64_t physical = up(config.physical_bytes, 65536);
    const uint64_t budget = info.address_limit_bytes ? info.address_limit_bytes / 2 : ~0ull;         // RLIMIT_AS counts addresses, used or not

    std::string why = "not asked for";
    for (int shared = config.aliases; shared >= 0 && pieces().empty(); --shared) {
        host_ = shared ? make_shared_memory(physical, pages_, mutex_, &why) : make_region_memory();
        if (host_) place(config, budget);
    }
    const Range largest = pieces().largest();
    if (largest.size() < (config.size || config.base ? kPage : kSmallestWindow)) {
        char text[200];
        std::snprintf(text, sizeof text, "ps4: no room below 1 TiB in this process's address space for the title's memory (the largest range the system gives has %llu MiB)",
                      hex(largest.size() >> 20));
        say(error, text);
        host_.reset();
        free_ = {};
        set_pieces({});
        return false;
    }
    missing_ = pieces().gaps(kUserArea, kUserAreaEnd);
    space_.base = largest.first;
    space_.console_addresses = missing_.empty();
    space_.aliases = host_->aliases();
    space_.physical_bytes = physical;
    space_.size = largest.size();

    uint64_t all = 0;
    for (const Range& r : pieces().parts(0, kGpuAddressLimit)) all += r.size();
    NUE_LOGI("ps4", "the title's memory: %llu MiB of addresses in %zu pieces, the largest %llu MiB at %llx; physical memory %s%s", hex(all >> 20), pieces().count(),
             hex(largest.size() >> 20), hex(largest.first), space_.aliases ? "can be at several addresses" : "is at one address at a time: ", space_.aliases ? "" : why.c_str());
    if (!config.base && !config.size && !missing_.empty()) {
        std::string list;
        for (size_t i = 0; i < missing_.size() && i < 12; ++i) {
            char text[64];
            std::snprintf(text, sizeof text, " %llx-%llx", hex(missing_[i].first), hex(missing_[i].end));
            list += text;
        }
        NUE_LOGI("ps4", "of the console's user area this process has taken %zu ranges, where a title cannot map at a fixed address:%s%s", missing_.size(), list.c_str(),
                 missing_.size() > 12 ? " ..." : "");
    }
    return true;
}

}  // namespace nue::legacy::ps4::memory
