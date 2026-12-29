// The list of virtual ranges (range_book.hpp).
#include "memory/range_book.hpp"

namespace nue::legacy::ps4::system::memory {
namespace {

Range cut(const Range& r, uint64_t first, uint64_t end) {
    Range out = r;
    out.address = std::max(first, r.address);
    out.bytes = std::min(end, r.end()) - out.address;
    if (r.kind != RangeKind::Reserved) out.offset += out.address - r.address;
    return out;
}
bool one_range(const Range& a, const Range& b) {
    return a.end() == b.address && a.kind == b.kind && a.object == b.object && a.protection == b.protection && a.traits == b.traits && a.memory_type == b.memory_type && a.name == b.name &&
           (a.kind == RangeKind::Reserved || a.offset + a.bytes == b.offset);
}

}  // namespace

const Range* RangeBook::at(uint64_t address) const {
    const auto next = ranges_.upper_bound(address);
    if (next == ranges_.begin()) return nullptr;
    const Range& r = std::prev(next)->second;
    return address < r.end() ? &r : nullptr;
}
const Range* RangeBook::after(uint64_t address) const {
    const auto next = ranges_.upper_bound(address);
    return next == ranges_.end() ? nullptr : &next->second;
}
std::vector<Range> RangeBook::parts(uint64_t first, uint64_t end) const {
    std::vector<Range> out;
    auto it = ranges_.upper_bound(first);
    if (it != ranges_.begin()) --it;
    for (; it != ranges_.end() && it->first < end; ++it) if (it->second.end() > first) out.push_back(cut(it->second, first, end));
    return out;
}
uint64_t RangeBook::charged(uint64_t first, uint64_t end) const {
    uint64_t bytes = 0;
    for (const Range& r : parts(first, end)) if (r.has(kCharged)) bytes += r.bytes;
    return bytes;
}

void RangeBook::set(Range r) {
    const uint64_t first = r.address, end = r.end();
    erase(first, end);
    if (r.has(kCharged)) charged_ += r.bytes;
    ranges_[first] = std::move(r);
    join(first, end);
}
void RangeBook::erase(uint64_t first, uint64_t end) {
    split(first);
    split(end);
    for (auto it = ranges_.lower_bound(first); it != ranges_.end() && it->first < end; it = ranges_.erase(it)) if (it->second.has(kCharged)) charged_ -= it->second.bytes;
}

void RangeBook::split(uint64_t at) {
    const auto next = ranges_.lower_bound(at);
    if (next == ranges_.begin()) return;
    Range& r = std::prev(next)->second;
    if (r.end() <= at) return;
    Range right = cut(r, at, r.end());
    r.bytes = at - r.address;
    ranges_.emplace_hint(next, at, std::move(right));
}
void RangeBook::join(uint64_t first, uint64_t end) {                    // from the range before `first` to the one that begins at `end`
    if (ranges_.empty()) return;
    auto it = ranges_.lower_bound(first);
    if (it != ranges_.begin()) --it;
    for (auto next = std::next(it); next != ranges_.end() && next->first <= end; next = std::next(it)) {
        if (!one_range(it->second, next->second)) { it = next; continue; }
        it->second.bytes += next->second.bytes;
        ranges_.erase(next);
    }
}

}  // namespace nue::legacy::ps4::system::memory
