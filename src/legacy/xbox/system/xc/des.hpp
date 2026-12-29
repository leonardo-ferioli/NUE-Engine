// DES (FIPS 46-3), with the key's table as the kernel lays it out: a title may keep a table in its data, and pass it by without a key.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::system::xc {

inline constexpr uint32_t kDesBlock = 8, kDesKey = 8, kDesRounds = 16;

// Two words for each round: the six bits for S1, S3, S5, S7 at bits 2, 10, 18, 26, the first bit of the box lowest; those for S2, S4, S6, S8 at bits 6, 14, 22, 30, around the end.
struct DesTable { uint32_t round[kDesRounds][2]; };
static_assert(sizeof(DesTable) == 128);

void des_key(DesTable& table, const uint8_t* key);
// One block. `in` and `out` may be the same.
void des_crypt(const DesTable& table, uint8_t* out, const uint8_t* in, bool encrypt);
// Three tables: encrypted with the first, decrypted with the second, encrypted with the third, or all of it back.
void des3_crypt(const DesTable* tables, uint8_t* out, const uint8_t* in, bool encrypt);

}  // namespace nue::legacy::xbox::system::xc
