// Capitals and small letters: Latin, Greek, Cyrillic, Armenian, as the kernel's table has them. One character becomes one character: what has no single partner stays (U+00DF),
// and so do some that have one (U+00B5, U+0131, U+017F).
#include "rtl/rtl.hpp"

#include <algorithm>
#include <span>

namespace nue::legacy::xbox::system::rtl {
namespace {

struct CaseRun { uint16_t first, last, step; int16_t distance; };       // of `first`, `first` + step ... `last`
#include "rtl/case_table.inc"

uint16_t convert(std::span<const CaseRun> table, uint16_t c) {
    const auto after = std::upper_bound(table.begin(), table.end(), c, [](uint16_t value, const CaseRun& run) { return value < run.first; });
    if (after == table.begin()) return c;
    const CaseRun& run = *(after - 1);
    return c <= run.last && (c - run.first) % run.step == 0 ? uint16_t(c + run.distance) : c;
}

uint16_t RtlUpcaseUnicodeChar(uint16_t character) { return to_upper(character); }
uint16_t RtlDowncaseUnicodeChar(uint16_t character) { return to_lower(character); }
// 0xFF, whose capital U+0178 is no 8-bit character, becomes '?'.
uint8_t RtlUpperChar(uint8_t character) { return to_upper(character); }
uint8_t RtlLowerChar(uint8_t character) { return to_lower(character); }
}  // namespace

uint16_t to_upper(uint16_t c) {
    if (c < 0x80) return c >= 'a' && c <= 'z' ? uint16_t(c - 32) : c;
    return convert(kToUpper, c);
}
uint16_t to_lower(uint16_t c) {
    if (c < 0x80) return c >= 'A' && c <= 'Z' ? uint16_t(c + 32) : c;
    return convert(kToLower, c);
}

void add_letters(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlUpcaseUnicodeChar);
    NUE_XBOX_EXPORT(e, RtlDowncaseUnicodeChar);
    NUE_XBOX_EXPORT(e, RtlUpperChar);
    NUE_XBOX_EXPORT(e, RtlLowerChar);
}

}  // namespace nue::legacy::xbox::system::rtl
