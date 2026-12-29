// Whole numbers of any size, for RSA: 32-bit words, the lowest first, as the kernel and its keys have them. Not hardened against somebody who measures the time.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace nue::legacy::xbox::system::xc {

using Number = std::vector<uint32_t>;                       // zeros at its top do no harm

Number number(const uint8_t* bytes, uint32_t words);        // lowest byte first
void store(const Number& n, uint8_t* bytes, uint32_t words);        // cut off or filled with zeros

bool is_zero(std::span<const uint32_t> n);
int compare(std::span<const uint32_t> a, std::span<const uint32_t> b);
Number sum(const Number& a, const Number& b);
Number difference(const Number& a, const Number& b);        // a is not less than b
Number product(const Number& a, const Number& b);
Number remainder(Number a, const Number& divisor);          // the divisor is not 0. As many words as the divisor has without the zeros at its top
Number power(const Number& base, const Number& exponent, const Number& modulus);

}  // namespace nue::legacy::xbox::system::xc
