// The books behind memory.hpp, as far as the other parts need them before package ps4-kernel-memory writes the whole: whole ranges, noted and forgotten as they were given.
#include "memory/memory.hpp"

#include <iterator>
#include <map>
#include <mutex>

namespace nue::legacy::ps4::system {
namespace {
struct Books { std::mutex mutex; std::map<uint64_t, RangeInfo> ranges; };
Books& books() { static auto* b = new Books; return *b; }
}  // namespace

void note_range(uint64_t address, uint64_t bytes, RangeKind kind, uint32_t protection, const char* name) {
    RangeInfo r;
    r.address = address;
    r.bytes = bytes;
    r.kind = kind;
    r.protection = protection;
    r.name = name ? name : "";
    Books& b = books();
    std::lock_guard lock(b.mutex);
    b.ranges[address] = std::move(r);
}
void forget_range(uint64_t address, uint64_t bytes) {
    Books& b = books();
    std::lock_guard lock(b.mutex);
    b.ranges.erase(b.ranges.lower_bound(address), b.ranges.lower_bound(address + bytes));
}
bool find_range(uint64_t address, bool or_next, RangeInfo& out) {
    Books& b = books();
    std::lock_guard lock(b.mutex);
    auto next = b.ranges.upper_bound(address);
    if (next != b.ranges.begin()) {
        const RangeInfo& before = std::prev(next)->second;
        if (address - before.address < before.bytes) { out = before; return true; }
    }
    if (!or_next || next == b.ranges.end()) return false;
    out = next->second;
    return true;
}

}  // namespace nue::legacy::ps4::system
