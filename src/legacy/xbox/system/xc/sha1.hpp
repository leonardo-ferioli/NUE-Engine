// SHA-1 (FIPS 180), with its state in the title's memory: 116 bytes, laid out as the kernel's.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::system::xc {

struct ShaContext {
    uint32_t FinishFlag;
    uint8_t Hash[20];
    uint32_t State[5];
    uint32_t Count[2];                                      // bytes so far, the high word first
    uint8_t Buffer[64];
};
static_assert(sizeof(ShaContext) == 116);
inline constexpr uint32_t kShaBlock = 64, kShaDigest = 20;

void sha_init(ShaContext& c);
void sha_update(ShaContext& c, const uint8_t* data, uint32_t bytes);
void sha_final(ShaContext& c, uint8_t* digest);             // leaves the context as sha_init does, ready for the next text

}  // namespace nue::legacy::xbox::system::xc
