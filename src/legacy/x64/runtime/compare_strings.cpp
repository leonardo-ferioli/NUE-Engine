// The comparison inside pcmpistri, pcmpistrm, pcmpestri and pcmpestrm (nue_legacy/x64/x64_system.h says what a, b and the immediate are). Intel's manual, volume 2, 4.1, describes
// it as a table of all pairs of elements and rules for the pairs of which one is after the end of its string; here each row of the table is a word of bits.
#include "nue_legacy/x64/x64_context.h"

namespace {

template <class T> struct Elements {
    static constexpr unsigned count = 16 / sizeof(T);
    static constexpr uint32_t all = (1u << count) - 1;
    T at[count];
    explicit Elements(const V256& v) { std::memcpy(at, v.b, sizeof at); }
    uint32_t equal_to(T v) const {                     // one bit per element
        uint32_t r = 0;
        for (unsigned i = 0; i < count; ++i) r |= uint32_t(at[i] == v) << i;
        return r;
    }
    uint32_t between(T low, T high) const {
        uint32_t r = 0;
        for (unsigned i = 0; i < count; ++i) r |= uint32_t(at[i] >= low && at[i] <= high) << i;
        return r;
    }
};

// One bit per element of b, before the negation.
template <class T> uint32_t compare(const V256& a_bits, const V256& b_bits, uint32_t a_length, uint32_t b_length, uint32_t how) {
    const Elements<T> a(a_bits), b(b_bits);
    constexpr uint32_t all = Elements<T>::all;
    const uint32_t in_a = (1u << a_length) - 1, in_b = (1u << b_length) - 1;
    uint32_t r = 0;
    switch (how) {
    case 0:                                            // any of the characters of a
        for (uint32_t i = 0; i < a_length; ++i) r |= b.equal_to(a.at[i]);
        return r & in_b;
    case 1:                                            // in one of the ranges of a; one without its upper end is none
        for (uint32_t i = 0; i + 1 < a_length; i += 2) r |= b.between(a.at[i], a.at[i + 1]);
        return r & in_b;
    case 2:                                            // the same at the same place; after both ends everything is
        for (unsigned i = 0; i < Elements<T>::count; ++i) r |= uint32_t(a.at[i] == b.at[i]) << i;
        return (r & in_a & in_b) | (all & ~(in_a | in_b));
    default:                                           // a starts here, or as much of it as there is room for: what would be past the last element of b counts as found
        r = all;
        for (uint32_t i = 0; i < a_length; ++i) r &= (b.equal_to(a.at[i]) & in_b) >> i | ~(all >> i);
        return r & all;
    }
}
template <class T> uint32_t length(const V256& v) {
    const Elements<T> e(v);
    uint32_t n = 0;
    while (n < Elements<T>::count && e.at[n] != 0) ++n;
    return n;
}

}  // namespace

uint32_t x64_compare_strings(const V256& a, const V256& b, uint32_t a_length, uint32_t b_length, uint32_t imm) {
    const uint32_t how = imm >> 2 & 3;
    uint32_t r;
    switch (imm & 3) {
    case 0: r = compare<uint8_t>(a, b, a_length, b_length, how); break;
    case 1: r = compare<uint16_t>(a, b, a_length, b_length, how); break;
    case 2: r = compare<int8_t>(a, b, a_length, b_length, how); break;
    default: r = compare<int16_t>(a, b, a_length, b_length, how); break;
    }
    switch (imm >> 4 & 3) {
    case 1: return r ^ (imm & 1 ? 0xFFu : 0xFFFFu);    // all of them negated
    case 3: return r ^ ((1u << b_length) - 1);         // those that are in b
    default: return r;
    }
}

uint32_t x64_string_length(const V256& v, uint32_t imm) { return imm & 1 ? length<uint16_t>(v) : length<uint8_t>(v); }
