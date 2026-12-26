#include "nue_legacy/arm/a32/module.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <algorithm>

namespace nue::legacy::arm {
namespace {
const A32Entry* entry_of(const A32Module& m, uint32_t key) {
    if (m.load_base) key -= *m.load_base;
    const A32Entry* const end = m.entries + m.entry_count;
    const A32Entry* const it = std::lower_bound(m.entries, end, key, [](const A32Entry& e, uint32_t k) { return e.key < k; });
    return it != end && it->key == key ? it : nullptr;
}
}  // namespace

void A32Code::attach(const A32Module& module) {
    if (module.version != kA32CodeVersion) stop("arm: the code of %s was made by another version of nue_arm_recomp (%u, and this is %u)", module.name, module.version, kA32CodeVersion);
    detach(module);
    modules_.push_back(&module);
}
void A32Code::detach(const A32Module& module) { std::erase(modules_, &module); }
void A32Code::set(uint32_t key, A32Function function) {
    if (function) set_[key] = function;
    else set_.erase(key);
}
A32Function A32Code::find(uint32_t key) const {
    if (const auto it = set_.find(key); it != set_.end()) return it->second;
    for (size_t i = modules_.size(); i-- > 0;) if (const A32Entry* const e = entry_of(*modules_[i], key)) return e->function;
    return nullptr;
}
std::vector<A32Code::Candidate> A32Code::candidates(uint32_t key) const {
    std::vector<Candidate> found;
    for (const A32Module* const m : modules_) if (const A32Entry* const e = entry_of(*m, key)) found.push_back({m, uint32_t(e - m->entries)});
    return found;
}

}  // namespace nue::legacy::arm
