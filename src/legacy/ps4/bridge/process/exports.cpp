// Who has which name. An image exports a few thousand names and imports as many, so they are found by hash (Images::exports).
#include "images.hpp"

#include "nue_legacy/ps4/bridge/nid.hpp"

namespace nue::legacy::ps4::process {
namespace {
constexpr uint8_t kLocal = 0, kGlobal = 1, kThreadLocal = 6;
}  // namespace

void add_exports(Images& all, Image& m) {
    const auto& symbols = m.file.symbols;
    for (uint32_t i = 1; i < symbols.size(); ++i) {
        const loader::Symbol& s = symbols[i];
        if (!s.defined || s.binding == kLocal || s.nid.empty()) continue;
        if (s.type == kThreadLocal ? s.value >= m.file.tls_memory_bytes : !m.file.segment_at(s.value)) continue;       // nowhere in the image
        all.exports[s.nid].push_back({&m, i});
        if (s.library.empty()) all.exports[std::string(std::string_view(nid_of(s.nid)))].push_back({&m, i});           // a whole name: found by its hash too
    }
    const auto place = [&](const char* name) { const loader::Symbol* s = find_own(all, m, nid_of(name)); return s && s->type != kThreadLocal ? m.at(s->value) : 0; };
    m.module_start = place("module_start");
    m.module_stop = place("module_stop");
}

const loader::Symbol* find_provider(const Images& all, const loader::Symbol& import, Image*& provider) {
    const auto known = all.exports.find(import.nid);
    if (known == all.exports.end()) return nullptr;
    const loader::Symbol* best = nullptr;
    int points = 0;
    for (const Offer& o : known->second) {
        const loader::Symbol& s = o.image->file.symbols[o.symbol];
        if (s.library != import.library || (s.type == kThreadLocal) != (import.type == kThreadLocal) || !o.image->broken.empty()) continue;
        const int p = 1 + (o.image->file.name == import.module ? 2 : 0) + (s.binding == kGlobal ? 1 : 0);       // a weak one only if there is no other
        if (p > points) { best = &s; points = p; provider = o.image; }                                          // the first that was loaded, of equals
    }
    return best;
}

const loader::Symbol* find_own(const Images& all, const Image& m, std::string_view nid) {
    const auto known = all.exports.find(std::string(nid));
    if (known == all.exports.end()) return nullptr;
    const loader::Symbol* best = nullptr;
    int points = 0;
    for (const Offer& o : known->second) {
        if (o.image != &m) continue;
        const loader::Symbol& s = m.file.symbols[o.symbol];
        const int p = 1 + (s.library == m.file.name ? 2 : 0) + (s.binding == kGlobal ? 1 : 0);
        if (p > points) { best = &s; points = p; }
    }
    return best;
}

}  // namespace nue::legacy::ps4::process
