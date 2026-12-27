#include "altivec/harness.hpp"

namespace nue::legacy::ppc::test {
namespace {
template <class T, size_t N> Bytes from_list(const T (&list)[N]) {      // each element one of the list
    Bytes b{};
    for (int n = 0; n < Work::count<T>; ++n) set_element<T>(b, n, list[noise() % N]);
    return b;
}
constexpr uint8_t kBytes[] = {0x00, 0x01, 0x02, 0x7E, 0x7F, 0x80, 0x81, 0xFE, 0xFF, 0x10, 0x55, 0xC0};
constexpr uint16_t kHalves[] = {0x0000, 0x0001, 0x007F, 0x0080, 0x00FF, 0x0100, 0x7FFE, 0x7FFF, 0x8000, 0x8001, 0xFF7F, 0xFF80, 0xFFFE, 0xFFFF, 0x4000, 0x5555};
constexpr uint32_t kWords[] = {0, 1, 2, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFE, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFF7FFF, 0xFFFF8000, 0xFFFFFFFE, 0xFFFFFFFF, 0x40000000, 0xC0000000};
constexpr uint32_t kSingles[] = {
    0x00000000, 0x80000000, 0x00000001, 0x80000001, 0x00400000, 0x007FFFFF, 0x807FFFFF, 0x00800000, 0x80800000, 0x00800001, 0x00FFFFFF,     // zeros, denormal numbers, the smallest others
    0x3F800000, 0xBF800000, 0x3F7FFFFF, 0x3F800001, 0x3F000000, 0xBF000000, 0x3FC00000, 0xBFC00000, 0x40200000, 0xBF7FFFFF, 0x3EAAAAAB,     // around 1 and the halves
    0x4B000000, 0x4AFFFFFF, 0xCAFFFFFF, 0x4B7FFFFF, 0x4EFFFFFF, 0x4F000000, 0xCF000000, 0xCF000001, 0x4F7FFFFF, 0x4F800000, 0xCF800000,     // where integers end
    0x42FBFFFF, 0x42FC0000, 0x42FE0000, 0x43000000, 0xC2FC0000, 0xC2FE0000, 0xC3000000, 0x7E800000, 0x7E7FFFFF, 0x7F000000, 0xFE800000,     // where estimates change
    0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000, 0x7F800001, 0xFF812345, 0x7FC00000, 0xFFC54321, 0x7FFFFFFF};                            // the largest, infinities, NaNs
uint32_t some_single() {
    const uint64_t x = noise();
    if (x % 5 == 0) return kSingles[(x >> 8) % std::size(kSingles)];
    if (x % 5 == 1) return uint32_t(x >> 32);
    return (uint32_t(x >> 32) & 0x807FFFFFu) | uint32_t(116 + (x >> 8) % 24) << 23;                          // near each other: sums where something cancels
}
}  // namespace

Bytes some_vector(tool::Op op) {
    Bytes b{};
    const uint64_t kind = noise() % 8;
    if (on_floats(op) && kind < 6 && op != tool::Op::vcfsx && op != tool::Op::vcfux) {
        for (int n = 0; n < 4; ++n) set_element<uint32_t>(b, n, some_single());
        return b;
    }
    if (kind < 2) return from_list(kBytes);
    if (kind < 4) return from_list(kHalves);
    if (kind < 6) return from_list(kWords);
    for (uint8_t& x : b) x = uint8_t(noise() >> 24);
    return b;
}

void level_counts(Vectors& s, const tool::Insn& i) {
    if (i.op != tool::Op::vsl && i.op != tool::Op::vsr) return;
    Bytes& b = s.v[i.rb()];
    for (uint8_t& x : b) x = uint8_t((x & ~7) | (b[15] & 7));
}

}  // namespace nue::legacy::ppc::test
