// options.locals, for every function of the program.
#include "tool/locals/locals.hpp"
#include "tool/parallel.hpp"
#include "tool/unit.hpp"

namespace nue::legacy::arm::tool {
namespace {
// What `true` stands for. 64-bit code: others measured it on whole games (README.md, "Speed"): with more than six general registers they became slower again, and eight vector
// registers leave half of an x86 processor's for what a function computes. 32-bit code: all of them, and the pass leaves out the ones that cost more than they save.
constexpr uint32_t kGeneral64 = 6, kVectors64 = 8, kGeneral32 = 15;
constexpr size_t kTogether = 64;                        // functions that one helper takes at a time
}  // namespace

void keep_registers(Unit& u) {
    const Locals& o = u.options.locals;
    if (!o.general && !o.vectors) return;
    const bool wide = u.program.isa == Isa::A64;
    locals::Ways ways;
    ways.general = o.general != Locals::kUsual ? o.general : wide ? kGeneral64 : kGeneral32;
    ways.vectors = !wide ? 0 : o.vectors != Locals::kUsual ? o.vectors : kVectors64;
    ways.convention = o.convention;
    ways.pages = !u.options.flat_memory;
    const std::unique_ptr<locals::Machine> machine = wide ? locals::a64_machine(ways) : locals::a32_machine(ways);

    std::vector<std::string*> texts;
    for (auto& [key, text] : u.code) texts.push_back(&text);
    std::vector<locals::Result> results(texts.size());
    in_parallel((texts.size() + kTogether - 1) / kTogether, [&](size_t part) {
        for (size_t i = part * kTogether; i < texts.size() && i < (part + 1) * kTogether; ++i) results[i] = locals::to_locals(*machine, *texts[i]);
    });
    size_t i = 0;
    for (const auto& [key, text] : u.code) {
        const locals::Result& r = results[i++];
        if (!r.refused.empty()) {
            const auto name = u.names.find(key);
            u.note("{}: its registers stay in the context: {}", name == u.names.end() ? fmt::format("{:X}", key) : name->second, r.refused);
        }
        u.kept[key] = {uint32_t(r.kept.count()), r.loads, r.stores, r.refused};
    }
}

}  // namespace nue::legacy::arm::tool
