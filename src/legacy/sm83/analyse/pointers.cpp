#include "analyse/pointers.hpp"
#include "analyse/walk.hpp"

#include <algorithm>

namespace nue::legacy::sm83::recomp {

void Pointers::stored(uint16_t cell, uint16_t target, int bank, const Location& by) {
    if (!sensible(target) || target < 0x0068) return;              // the places of RST and of the interrupts are numbers more often than addresses
    std::vector<Stored>& list = cells_[cell].stored;
    const Stored s{target, target < 0x4000 ? 0 : bank, by};
    if (std::find(list.begin(), list.end(), s) != list.end()) return;
    list.push_back(s);
    new_ = true;
}

void Pointers::used(uint16_t cell, const Origin& origin, const std::vector<uint16_t>& banks) {
    std::vector<Used>& list = cells_[cell].used;
    const Used u{origin, banks};
    if (std::find(list.begin(), list.end(), u) != list.end()) return;
    list.push_back(u);
    new_ = true;
}

bool Pointers::explore(Walk& walk) {
    if (!new_) return false;
    new_ = false;
    for (const auto& [cell, pair] : cells_) {
        for (const Used& u : pair.used) {
            for (const Stored& s : pair.stored) {
                if (!walk.graph().decoded(u.origin.site) || !walk.graph().decoded(s.by)) continue;
                const std::vector<uint16_t> own{uint16_t(s.bank < 0 ? 0 : s.bank)};
                for (uint16_t bank : s.bank >= 0 ? own : u.banks) {
                    const Location to = at(bank, s.target);
                    if (walk.go(u.origin.site, to, Found::pointer, Strength::guess, walk.nothing_known(to), false)) walk.note(u.origin, true);
                }
            }
        }
    }
    return true;
}

}  // namespace nue::legacy::sm83::recomp
