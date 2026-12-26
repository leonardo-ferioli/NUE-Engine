#include "decode/matcher.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::arm::tool {

uint32_t field(const Row& row, uint32_t word, char letter) {
    uint32_t v = 0;
    const uint32_t width = uint32_t(std::strlen(row.pattern));
    for (uint32_t i = 0; i < width; ++i) if (row.pattern[i] == letter) v = v << 1 | (word >> (width - 1 - i) & 1);
    return v;
}
bool has_field(const Row& row, char letter) { return std::strchr(row.pattern, letter) != nullptr; }

Table::Table(std::vector<Row> rows, Index index, uint32_t lists) : rows_(std::move(rows)), lists_(lists), index_(index) {
    for (uint32_t i = 0; i < lists; ++i)
        for (const Row& r : rows_) if ((i & index_(r.mask)) == index_(r.value)) lists_[i].push_back(&r);
}

std::vector<Row> by_precision(std::vector<Row> rows, const std::vector<std::string_view>& first) {
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.fixed > b.fixed; });
    std::stable_partition(rows.begin(), rows.end(), [&](const Row& r) { return std::find(first.begin(), first.end(), r.name) != first.end(); });
    return rows;
}

}  // namespace nue::legacy::arm::tool
