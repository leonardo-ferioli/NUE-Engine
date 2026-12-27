#include "a32/emit/writer.hpp"

#include <algorithm>
#include <numeric>

namespace nue::legacy::arm::tool::a32 {
namespace {

// Two functions that share their end have the same landing, and either row is right: the first stays. A row for each key is what the table's search expects.
void one_row_each(Unit& unit) {
    std::vector<size_t> order(unit.entries.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return unit.entries[a].key < unit.entries[b].key; });
    order.erase(std::unique(order.begin(), order.end(), [&](size_t a, size_t b) { return unit.entries[a].key == unit.entries[b].key; }), order.end());
    std::vector<Entry> entries;
    std::vector<Extent> extents;
    for (const size_t n : order) {
        entries.push_back(unit.entries[n]);
        if (n < unit.extents.size()) extents.push_back(unit.extents[n]);
    }
    unit.entries = std::move(entries);
    unit.extents = std::move(extents);
}

}  // namespace

void translate(Unit& unit) {
    if (unit.program.isa == Isa::V8A32) { unit.problem("{}: 32-bit titles of the Switch are not translated yet", unit.program.name); return; }
    if (unit.program.isa == Isa::V6K) unit.options.flat_memory = true;
    const Image image(unit.program);
    const Analysis analysis = analyse(unit, image);
    const Facts facts = facts_of(unit, image, analysis);
    for (const auto& [key, function] : analysis.functions) emit(unit, image, analysis, function, &facts);
    one_row_each(unit);
}

}  // namespace nue::legacy::arm::tool::a32
