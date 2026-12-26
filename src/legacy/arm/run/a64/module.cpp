#include "nue_legacy/arm/a64/module.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <algorithm>
#include <cstdio>
#include <unordered_map>

namespace nue::legacy::arm {

struct A64Code::Impl {
    struct Loaded { const A64Module* module; uint64_t image; };
    std::vector<Loaded> loaded;
    std::unordered_map<uint64_t, A64Function> set;
    const Loaded* at(uint64_t address) const {
        for (const Loaded& l : loaded) if (address - l.image < l.module->image_bytes) return &l;
        return nullptr;
    }
};

A64Code::A64Code() : impl_(new Impl) {}
A64Code::~A64Code() = default;

void A64Code::attach(const A64Module& module, uint64_t image) {
    if (module.version != kA64CodeVersion) stop("arm: the code of %s was made by another version of nue_arm_recomp (%u, and this is %u)", module.name, module.version, kA64CodeVersion);
    detach(module);
    *module.image = image;
    impl_->loaded.push_back({&module, image});
}
void A64Code::detach(const A64Module& module) { std::erase_if(impl_->loaded, [&](const Impl::Loaded& l) { return l.module == &module; }); }
void A64Code::set(uint64_t address, A64Function function) {
    if (function) impl_->set[address] = function;
    else impl_->set.erase(address);
}
A64Function A64Code::find(uint64_t address) const {
    if (const auto it = impl_->set.find(address); it != impl_->set.end()) return it->second;
    const Impl::Loaded* const l = impl_->at(address);
    if (!l) return nullptr;
    const uint32_t offset = uint32_t(address - l->image);
    const A64Entry* const end = l->module->entries + l->module->entry_count;
    const A64Entry* const it = std::lower_bound(l->module->entries, end, offset, [](const A64Entry& e, uint32_t o) { return e.offset < o; });
    return it != end && it->offset == offset ? it->function : nullptr;
}
bool A64Code::resume_point(uint64_t address) const {
    const Impl::Loaded* const l = impl_->at(address);
    if (!l) return false;
    const uint32_t offset = uint32_t(address - l->image);
    const A64ResumePoint* const end = l->module->resume_points + l->module->resume_count;
    const A64ResumePoint* const it = std::lower_bound(l->module->resume_points, end, offset, [](const A64ResumePoint& p, uint32_t o) { return p.offset < o; });
    return it != end && it->offset == offset;
}
const A64Module* A64Code::module_at(uint64_t address, uint64_t* offset) const {
    const Impl::Loaded* const l = impl_->at(address);
    if (l && offset) *offset = address - l->image;
    return l ? l->module : nullptr;
}
std::string A64Code::describe(uint64_t address) const {
    char text[160];
    if (const Impl::Loaded* const l = impl_->at(address)) std::snprintf(text, sizeof text, "%s+0x%llx", l->module->name, static_cast<unsigned long long>(address - l->image));
    else std::snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(address));
    return text;
}

}  // namespace nue::legacy::arm
