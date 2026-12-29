#include "cache.hpp"
#include "find.hpp"
#include "host_functions.hpp"
#include "places.hpp"
#include "nue_legacy/arm/stop.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

namespace nue::legacy::arm {
using namespace a64_run;

thread_local constinit Cache a64_run::t_cache{};

struct A64Code::Impl {
    // These three are read by any thread at any time.
    Places places;
    HostFunctions host;
    Number number;
    // The rest belongs to whoever has the lock.
    std::mutex mutex;
    std::vector<Place> now;                                                 // by address
    std::vector<std::unique_ptr<Table>> tables;                             // of every module that was ever here: a thread may still be looking, and it may come back
    std::map<uint64_t, std::string> names;

    const Table& table_of(const A64Module& module) {
        for (const auto& t : tables) if (&t->module() == &module && t->still(module)) return *t;
        return *tables.emplace_back(std::make_unique<Table>(module));
    }
    static bool holds(const Place& p, uint64_t address) { return address - p.image < p.bytes; }
    static std::vector<Place> without(const A64Module& module, std::vector<Place> places) {
        std::erase_if(places, [&](const Place& p) { return &p.table->module() == &module; });
        return places;
    }
    A64Function find(uint64_t address) const {
        Cache& cache = t_cache;
        const uint64_t before = number.now();
        Cache::Slot& slot = cache.slot(address);
        if (cache.number == before && slot.address == address && slot.function) [[likely]] return slot.function;
        return look(address, before);
    }
    [[gnu::noinline]] A64Function look(uint64_t address, uint64_t before) const {
        const A64Function f = search(address);
        Cache& cache = t_cache;
        if (cache.number != before) { std::memset(&cache, 0, sizeof cache); cache.number = before; }
        if (f) cache.slot(address) = {address, f};                          // that nothing is there is not kept: who asks for such a place is about to stop
        return f;
    }
    A64Function search(uint64_t address) const {
        Place p;
        if (!places.at(address, p)) return host.at(address);
        if (p.table->replaced.load(std::memory_order_acquire)) [[unlikely]] if (const A64Function f = host.at(address)) return f;
        return p.table->at(uint32_t(address - p.image));
    }
};

A64Code::A64Code() : impl_(new Impl) {}
A64Code::~A64Code() = default;

void A64Code::attach(const A64Module& module, uint64_t image) {
    if (module.version != kA64CodeVersion) stop("arm: the code of %s was made by another version of nue_arm_recomp (%u, and this is %u)", module.name, module.version, kA64CodeVersion);
    if (image & 3 || image + module.image_bytes < image) stop("arm: %s cannot be at %llx: instructions are at multiples of 4", module.name, static_cast<unsigned long long>(image));
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    const Table& table = impl_->table_of(module);
    std::vector<Place> next = Impl::without(module, impl_->now);
    const Place place = {image, module.image_bytes, &table};
    const auto behind = std::lower_bound(next.begin(), next.end(), image, [](const Place& p, uint64_t v) { return p.image < v; });
    const Place* const other = behind != next.end() && Impl::holds(place, behind->image) ? &*behind : behind != next.begin() && Impl::holds(behind[-1], image) ? &behind[-1] : nullptr;
    if (other)
        stop("arm: %s cannot be at %llx (0x%x bytes): %s is at %llx (0x%x bytes)", module.name, static_cast<unsigned long long>(image), module.image_bytes, other->table->module().name,
             static_cast<unsigned long long>(other->image), other->table->module().image_bytes);
    next.insert(behind, place);
    if (module.image) *module.image = image;
    // While it moves somebody may still find it at the old place: there `replaced` stays as it is, which costs time and changes no answer.
    const bool moves = next.size() == impl_->now.size(), replaced = impl_->host.any(image, module.image_bytes);
    if (replaced || !moves) table.replaced.store(replaced, std::memory_order_release);
    impl_->places.replace(next);
    impl_->number.change();
    impl_->now = std::move(next);
}
void A64Code::detach(const A64Module& module) {
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    std::vector<Place> next = Impl::without(module, impl_->now);
    if (next.size() == impl_->now.size()) return;
    impl_->places.replace(next);
    impl_->number.change();
    impl_->now = std::move(next);
}
void A64Code::set(uint64_t address, A64Function function) {
    if (!address) stop("arm: a host function at address 0, which a guest takes for none");
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->host.set(address, function);
    for (const Place& p : impl_->now)
        if (Impl::holds(p, address)) p.table->replaced.store(function || impl_->host.any(p.image, p.bytes), std::memory_order_release);
    impl_->number.change();
}
void A64Code::name(uint64_t address, std::string_view text) {
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->names[address] = text;
}

A64Function A64Code::find(uint64_t address) const { return impl_->find(address); }
bool A64Code::resume_point(uint64_t address) const {
    Place p;
    if (!impl_->places.at(address, p)) return false;
    const A64Module& m = p.table->module();
    const uint32_t offset = uint32_t(address - p.image);
    const A64ResumePoint* const end = m.resume_points + m.resume_count;
    const A64ResumePoint* const it = std::lower_bound(m.resume_points, end, offset, [](const A64ResumePoint& r, uint32_t o) { return r.offset < o; });
    return it != end && it->offset == offset;
}
const A64Module* A64Code::module_at(uint64_t address, uint64_t* offset) const {
    Place p;
    if (!impl_->places.at(address, p)) return nullptr;
    if (offset) *offset = address - p.image;
    return &p.table->module();
}
std::string A64Code::describe(uint64_t address) const {
    {
        const std::lock_guard<std::mutex> lock(impl_->mutex);
        if (const auto it = impl_->names.find(address); it != impl_->names.end()) return it->second;
    }
    char text[160];
    uint64_t offset;
    if (const A64Module* const m = module_at(address, &offset)) std::snprintf(text, sizeof text, "%s+0x%llx", m->name, static_cast<unsigned long long>(offset));
    else std::snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(address));
    return text;
}

namespace a64_run {

// Here, so that the compiler can put the search into it: this is on the way of every call through a pointer.
A64Function find_in_code(A64Context& c, uint64_t target) { return c.code ? code_of(c)->find(target) : nullptr; }
std::string where(const A64Context& c, uint64_t address) {
    if (c.code) return code_of(c)->describe(address);
    char text[32];
    std::snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(address));
    return text;
}

}  // namespace a64_run
}  // namespace nue::legacy::arm
