// The functions of a processor by their keys: a hash table (open addressing, at most half full) whose slots begin a chain of rows, one for each module that has the key. The
// contexts keep 1024 answers of their own in front of it (context.h), so it is asked for jumps through pointers that collide there, and for new ones.
//
// What a look costs on the CI's machine: 7 ns among 2,000 functions and 21 ns among 100,000, where most of it is the memory of the table; 1 to 3 ns when the context has the
// answer itself. To attach a module costs 50 ns for each function. test_a32_run_lookup.cpp prints it, README.md has the rest.
#include "nue_legacy/arm/a32/module.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <algorithm>
#include <bit>
#include <cstdio>

namespace nue::legacy::arm {
namespace {
constexpr uint32_t kGuessedBytes = 0x1000;                      // of the last function of a module that does not say how long its functions are
}  // namespace

const A32Code::Slot* A32Code::slot(uint32_t key) const {
    if (slots_.empty()) return nullptr;
    const size_t mask = slots_.size() - 1;
    for (size_t i = key * 0x9E3779B1u >> shift_;; i = (i + 1) & mask) {
        const Slot& s = slots_[i];
        if (s.first.module == kFree) return nullptr;
        if (s.key == key) return &s;
    }
}
A32Code::Slot& A32Code::make_slot(uint32_t key) {               // after make_room()
    const size_t mask = slots_.size() - 1;
    size_t i = key * 0x9E3779B1u >> shift_;
    for (; slots_[i].first.module != kFree; i = (i + 1) & mask) if (slots_[i].key == key) return slots_[i];
    ++used_;
    slots_[i] = {key, {kNone, 0}};
    return slots_[i];
}
// Keys that nobody has any more stay in their slots, for modules that come back to the same place; they are left behind when the table grows.
void A32Code::make_room(size_t more) {
    if ((used_ + more) * 2 <= slots_.size()) return;
    size_t live = more;
    for (const Slot& s : slots_) live += s.first.module != kFree && s.first.module != kNone;
    std::vector<Slot> old(std::bit_ceil(std::max<size_t>(live * 3, 16)), Slot{0, {kFree, 0}});
    old.swap(slots_);
    shift_ = 32 - uint32_t(std::countr_zero(slots_.size()));
    used_ = 0;
    for (const Slot& s : old) if (s.first.module != kFree && s.first.module != kNone) make_slot(s.key).first = s.first;
}

void A32Code::attach(const A32Module& module) {
    if (module.version != kA32CodeVersion) stop("arm: the code of %s was made by another version of nue_arm_recomp (%u, and this is %u)", module.name, module.version, kA32CodeVersion);
    detach(module);
    const uint32_t index = uint32_t(std::find_if(loaded_.begin(), loaded_.end(), [](const Loaded& l) { return !l.module; }) - loaded_.begin());
    if (index == loaded_.size()) loaded_.emplace_back();
    Loaded& l = loaded_[index];
    l.module = &module;
    l.base = module.load_base ? *module.load_base : 0;
    l.next.resize(module.entry_count);
    make_room(module.entry_count);
    for (uint32_t row = 0; row < module.entry_count; ++row) {
        Slot& s = make_slot(module.entries[row].key + l.base);
        Link& first = s.first.module == kHost ? hosts_[s.first.row].next : s.first;     // a host function goes before all of them
        l.next[row] = first;
        first = {index, row};
    }
    if (module.entry_count) {
        l.low = (module.entries[0].key & ~1u) + l.base;
        l.high = (module.entries[module.entry_count - 1].key & ~1u) + l.base + (module.extents ? 2 : kGuessedBytes);
        if (module.extents) for (uint32_t row = 0; row < module.entry_count; ++row) {
            const A32Extent& e = module.extents[row];
            l.low = std::min(l.low, e.address + l.base);
            l.high = std::max(l.high, e.address + l.base + e.size);
        }
    }
    if (read_) prepare(l);
    modules_.push_back(&module);
}
void A32Code::detach(const A32Module& module) {
    const auto found = std::find_if(loaded_.begin(), loaded_.end(), [&](const Loaded& l) { return l.module == &module; });
    if (found == loaded_.end()) return;
    const uint32_t index = uint32_t(found - loaded_.begin());
    const Loaded gone = std::move(*found);
    for (uint32_t row = 0; row < module.entry_count; ++row) {
        Slot& s = make_slot(module.entries[row].key + gone.base);                       // it is there
        Link* at = s.first.module == kHost ? &hosts_[s.first.row].next : &s.first;
        while (at->module != index || at->row != row) at = &loaded_[at->module].next[at->row];
        *at = gone.next[row];
    }
    *found = Loaded();
    std::erase(modules_, &module);
}
void A32Code::set(uint32_t key, A32Function function) {
    if (!function && !slot(key)) return;
    make_room(1);
    Slot& s = make_slot(key);
    if (s.first.module == kHost) {
        const uint32_t row = s.first.row;
        hosts_[row].function = function;
        if (function) return;
        s.first = hosts_[row].next;
        free_hosts_.push_back(row);
        return;
    }
    if (!function) return;
    uint32_t row = uint32_t(hosts_.size());
    if (free_hosts_.empty()) hosts_.emplace_back();
    else { row = free_hosts_.back(); free_hosts_.pop_back(); }
    hosts_[row] = {function, s.first};
    s.first = {kHost, row};
}

A32Code::Link A32Code::pick(uint32_t key) const {
    const Slot* const s = slot(key);
    if (!s) return {kNone, 0};
    return read_ && s->first.module < kHost ? choose(s->first) : s->first;
}
A32Function A32Code::function(Link link) const {
    if (link.module < kHost) return loaded_[link.module].module->entries[link.row].function;
    return link.module == kHost ? hosts_[link.row].function : nullptr;
}
A32Function A32Code::find(uint32_t key) const {
    const Link link = pick(key);
    if (read_ && link.module < kHost) loaded_[link.module].answered = true;
    return function(link);
}
std::vector<A32Code::Candidate> A32Code::candidates(uint32_t key) const {
    std::vector<Candidate> found;
    const Slot* const s = slot(key);
    if (!s) return found;
    for (Link l = s->first.module == kHost ? hosts_[s->first.row].next : s->first; l.module < kHost; l = loaded_[l.module].next[l.row]) found.push_back({loaded_[l.module].module, l.row});
    return found;
}

// ---- what is where
A32Code::Place A32Code::at(uint32_t address) const {
    Place best;
    bool sure = false;
    for (Loaded& l : loaded_) {
        if (!l.module || (address & ~1u) - l.low >= l.high - l.low) continue;
        const A32Entry* const first = l.module->entries;
        const A32Entry* row = std::upper_bound(first, first + l.module->entry_count, (address | 1) - l.base, [](uint32_t a, const A32Entry& e) { return a < e.key; });
        if (row == first) continue;
        --row;
        const uint32_t key = row->key + l.base;
        const bool here = l.span.empty() || there(l, l.span[size_t(row - first)]);
        if (!best.module || (here && !sure) || (here == sure && key > best.key)) { best = {l.module, key, row->function}; sure = here; }
    }
    return best;
}
bool A32Code::landing(uint32_t key) const {
    const Link link = pick(key);
    if (link.module >= kHost) return false;
    const A32Entry* const entries = loaded_[link.module].module->entries;
    const A32Function f = entries[link.row].function;
    for (uint32_t row = link.row; row-- > 0 && link.row - row <= 64;) if (entries[row].function == f) return true;
    return false;
}
std::string A32Code::describe(uint32_t address) const {
    char text[192];
    const Place p = at(address);
    const uint32_t from = p.key & ~1u, here = address & ~1u;
    if (!p.module) std::snprintf(text, sizeof text, "%08x", here);
    else if (from == here) std::snprintf(text, sizeof text, "%08x (%s)", here, p.module->name);
    else std::snprintf(text, sizeof text, "%08x (%s, 0x%x behind %08x)", here, p.module->name, here - from, from);
    return text;
}

}  // namespace nue::legacy::arm
