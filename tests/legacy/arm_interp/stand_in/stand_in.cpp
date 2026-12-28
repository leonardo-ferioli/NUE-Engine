#include "stand_in/stand_in.hpp"
#undef a32_default_host
#undef ArenaMemory

#include "nue_legacy/arm/stop.hpp"
#include "nue_legacy/arm_interp/interp.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <filesystem>
#include <vector>

using namespace nue::legacy::arm;

namespace stand_in {
namespace {

struct Loaded {
    Program program;
    std::vector<A32Entry> entries;
    std::vector<uint8_t> pages;                                 // the code in whole pages, when the test did not map it
};
std::deque<Loaded>& all() { static std::deque<Loaded> programs; return programs; }                 // a deque: what is in it stays where it is

#ifdef STAND_IN_COSTS
constexpr A32InterpCosts kOnes;                                 // the defaults of [cycles]: every access takes one
constexpr const A32InterpCosts* kCosts = &kOnes;
#else
constexpr const A32InterpCosts* kCosts = nullptr;
#endif

// The code where the guest has it, for tests that gave the guest no memory there.
void map(A32Context& c, uint32_t address) {
    if (c.read_pages[address >> kA32PageShift]) return;
    for (Loaded& l : all()) {
        const Segment& s = l.program.segments.at(0);
        const uint32_t start = uint32_t(s.address);
        if (address < start || address >= start + s.bytes.size()) continue;
        if (start & (kA32PageBytes - 1)) stop("stand_in: the code of %s does not begin with a page", l.program.name.c_str());
        l.pages = s.bytes;
        l.pages.resize((l.pages.size() + kA32PageBytes - 1) / kA32PageBytes * kA32PageBytes);
        for (uint32_t at = 0; at < l.pages.size(); at += kA32PageBytes) const_cast<uint8_t**>(c.read_pages)[(start + at) >> kA32PageShift] = l.pages.data() + at;
        return;
    }
}

template <Isa isa> void row(A32Context& c, uint8_t* base) {
    if (!base) map(c, c.r[15] & ~1u);
    a32_interpret(c, base, c.r[15], isa, kCosts);
}
void miss(A32Context& c, uint8_t* base, uint32_t key) { a32_interpret(c, base, key, static_cast<const A32Code*>(c.code)->modules()[0]->isa, kCosts); }

}  // namespace

A32Module module(const char* name) {
    Loaded& l = all().emplace_back();
    std::string error;
    if (!load(std::filesystem::path(STAND_IN_FOLDER) / name, l.program, &error)) stop("stand_in: %s", error.c_str());
    const Isa isa = l.program.isa;
    const A32Function function = isa == Isa::V4T ? &row<Isa::V4T> : isa == Isa::V5TE ? &row<Isa::V5TE> : &row<Isa::V6K>;
    for (const Function& f : l.program.functions) l.entries.push_back({uint32_t(f.address), function});
    std::sort(l.entries.begin(), l.entries.end(), [](const A32Entry& a, const A32Entry& b) { return a.key < b.key; });
    l.entries.erase(std::unique(l.entries.begin(), l.entries.end(), [](const A32Entry& a, const A32Entry& b) { return a.key == b.key; }), l.entries.end());
    A32Module m{};
    m.version = kA32CodeVersion;
    m.name = l.program.name.c_str();
    m.isa = isa;
    m.processor = l.program.processor;
    m.overlay = l.program.overlay;
    m.code_hash = code_hash(l.program);
    m.entries = l.entries.data();
    m.entry_count = uint32_t(l.entries.size());
    return m;
}

const A32Host& host() {
    static const A32Host with_interpreter = [] {
        A32Host h = a32_default_host();
        h.miss = &miss;
        return h;
    }();
    return with_interpreter;
}

std::unique_ptr<Arena> Arena::create(const nue::legacy::ArenaConfig& config) {
    auto arena = std::make_unique<Arena>();
    arena->memory_ = nue::legacy::ArenaMemory::create(config);
    return arena->memory_ ? std::move(arena) : nullptr;
}
nue_result Arena::commit(uint32_t address, uint32_t bytes, uint32_t protection) {
    if (!loaded_) {
        loaded_ = true;
        for (const Loaded& l : all()) {
            if (l.program.isa != Isa::V6K) continue;
            const Segment& s = l.program.segments.at(0);
            if (const nue_result r = memory_->commit(uint32_t(s.address), uint32_t(s.bytes.size()), nue::legacy::kPageReadWrite); r != NUE_OK) return r;
            std::memcpy(base() + s.address, s.bytes.data(), s.bytes.size());
        }
    }
    return memory_->commit(address, bytes, protection);
}

}  // namespace stand_in
