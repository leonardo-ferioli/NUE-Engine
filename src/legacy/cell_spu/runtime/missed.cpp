#include "runtime/missed.hpp"

#include <algorithm>
#include <compare>
#include <map>
#include <mutex>

namespace nue::legacy::cell_spu {
namespace {
constexpr size_t kMost = 4096;                                          // a program that makes new code all the time must not fill the memory: what comes later is one entry, all zero

struct Key {
    uint32_t address = 0, bytes = 0;
    uint64_t identity = 0;
    auto operator<=>(const Key&) const = default;
};
struct All {
    std::mutex mutex;
    std::map<Key, MissedCode> codes;                                    // its nodes do not move
};
All& all_missed() {                                                     // never destroyed, as the registry
    static All& all = *new All;
    return all;
}
}  // namespace

MissedCode& missed_code(const uint8_t* ls, const Extent& extent, uint64_t identity, bool& first) {
    All& all = all_missed();
    const std::lock_guard lock(all.mutex);
    const Key key{extent.address, extent.bytes, identity};
    first = false;
    if (const auto known = all.codes.find(key); known != all.codes.end()) return known->second;
    first = all.codes.size() < kMost;
    if (!first) return all.codes[Key{}];
    MissedCode& code = all.codes[key];
    code.hash = code_hash({ls + extent.address, extent.bytes});
    return code;
}

std::vector<Missed> missed() {
    std::vector<Missed> list;
    All& all = all_missed();
    {
        const std::lock_guard lock(all.mutex);
        for (const auto& [key, code] : all.codes) {
            if (const uint64_t n = code.instructions.load(std::memory_order_relaxed)) list.push_back({key.address, key.bytes, code.hash, n});
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Missed& a, const Missed& b) { return a.instructions > b.instructions; });
    return list;
}

}  // namespace nue::legacy::cell_spu
