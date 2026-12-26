// Finds the row of a decode table that an instruction word matches. A row is a string of 0, 1, letters (fields) and - (does not matter), one for each bit, as in
// third_party/dynarmic. The same matcher serves A32, T32 and A64.
#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

namespace nue::legacy::arm::tool {

// What came first: an architecture of the 32-bit processors, or for A64 the base of ARMv8.0 and the extensions after it.
enum class Since : uint8_t { V4, V5, V6, V7, V8, BASE, LSE, RCPC, LATER };

struct Row {
    uint16_t op;                        // of the table's enumeration
    Since since;
    uint8_t fixed;                      // how many bits are 0 or 1
    uint32_t mask, value;
    const char* name;
    const char* pattern;
};
constexpr Row make_row(uint32_t op, Since since, const char* name, const char* pattern) {
    Row r{uint16_t(op), since, 0, 0, 0, name, pattern};
    for (const char* p = pattern; *p; ++p) {
        r.mask <<= 1;
        r.value <<= 1;
        if (*p == '0' || *p == '1') { r.mask |= 1; r.value |= uint32_t(*p == '1'); ++r.fixed; }
    }
    return r;
}
// The bits of a field, from the highest down, also when they are not together.
uint32_t field(const Row& row, uint32_t word, char letter);
bool has_field(const Row& row, char letter);

class Table {
public:
    using Index = uint32_t (*)(uint32_t word);      // picks the bits that divide the table; applied to words, masks and values alike
    // `rows` in the order they are to be tried in.
    Table(std::vector<Row> rows, Index index, uint32_t lists);
    const Row* find(uint32_t word, Since newest) const {
        for (const Row* r : lists_[index_(word)]) if ((word & r->mask) == r->value && r->since <= newest) return r;
        return nullptr;
    }
    const std::vector<Row>& rows() const { return rows_; }
private:
    std::vector<Row> rows_;
    std::vector<std::vector<const Row*>> lists_;
    Index index_;
};
// The usual order: rows with more fixed bits first, and those of `first` before all of them.
std::vector<Row> by_precision(std::vector<Row> rows, const std::vector<std::string_view>& first = {});

}  // namespace nue::legacy::arm::tool
