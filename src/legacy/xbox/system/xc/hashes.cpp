// SHA-1, the authentication code made of it, and RC4.
#include "xc/sha1.hpp"
#include "xc/xc.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::xbox::system::xc {
namespace {

void XcSHAInit(X86Context& ctx, uint32_t context) { sha_init(*Kernel::of(ctx).ptr<ShaContext>(context)); }
void XcSHAUpdate(X86Context& ctx, uint32_t context, uint32_t data, uint32_t bytes) {
    Kernel& k = Kernel::of(ctx);
    sha_update(*k.ptr<ShaContext>(context), k.ptr<uint8_t>(data), bytes);
}
void XcSHAFinal(X86Context& ctx, uint32_t context, uint32_t digest) {
    Kernel& k = Kernel::of(ctx);
    sha_final(*k.ptr<ShaContext>(context), k.ptr<uint8_t>(digest));
}

// HMAC of two texts, one after the other. The kernel cuts a key of more than 64 bytes instead of hashing it: with such keys the result is not that of RFC 2104.
void XcHMAC(X86Context& ctx, uint32_t key, uint32_t key_bytes, uint32_t first, uint32_t first_bytes, uint32_t second, uint32_t second_bytes, uint32_t digest) {
    Kernel& k = Kernel::of(ctx);
    uint8_t inner[kShaBlock], outer[kShaBlock], sum[kShaDigest];
    std::memset(inner, 0x36, sizeof inner);
    std::memset(outer, 0x5C, sizeof outer);
    const uint8_t* const secret = k.ptr<uint8_t>(key);
    for (uint32_t n = 0; n < std::min(key_bytes, kShaBlock); ++n) {
        inner[n] ^= secret[n];
        outer[n] ^= secret[n];
    }
    ShaContext c;
    sha_init(c);
    sha_update(c, inner, sizeof inner);
    sha_update(c, k.ptr<uint8_t>(first), first_bytes);
    sha_update(c, k.ptr<uint8_t>(second), second_bytes);
    sha_final(c, sum);
    sha_update(c, outer, sizeof outer);                     // sha_final has begun a new one
    sha_update(c, sum, sizeof sum);
    sha_final(c, k.ptr<uint8_t>(digest));
}

struct Rc4 { uint8_t S[256], x, y; };
static_assert(sizeof(Rc4) == 258);
void XcRC4Key(X86Context& ctx, uint32_t state, uint32_t key_bytes, uint32_t key) {
    Kernel& k = Kernel::of(ctx);
    Rc4& r = *k.ptr<Rc4>(state);
    const uint8_t* const secret = k.ptr<uint8_t>(key);
    for (uint32_t n = 0; n < 256; ++n) r.S[n] = uint8_t(n);
    r.x = r.y = 0;
    if (!key_bytes) return;
    uint8_t j = 0;
    for (uint32_t n = 0; n < 256; ++n) {
        j = uint8_t(j + r.S[n] + secret[n % key_bytes]);
        std::swap(r.S[n], r.S[j]);
    }
}
void XcRC4Crypt(X86Context& ctx, uint32_t state, uint32_t bytes, uint32_t data) {
    Kernel& k = Kernel::of(ctx);
    Rc4& r = *k.ptr<Rc4>(state);
    uint8_t* const p = k.ptr<uint8_t>(data);
    for (uint32_t n = 0; n < bytes; ++n) {
        r.y = uint8_t(r.y + r.S[++r.x]);
        std::swap(r.S[r.x], r.S[r.y]);
        p[n] ^= r.S[uint8_t(r.S[r.x] + r.S[r.y])];
    }
}
}  // namespace

void add_hashes(Kernel& k) {
    NUE_XBOX_CRYPTO(k, ShaInit, XcSHAInit);
    NUE_XBOX_CRYPTO(k, ShaUpdate, XcSHAUpdate);
    NUE_XBOX_CRYPTO(k, ShaFinal, XcSHAFinal);
    NUE_XBOX_CRYPTO(k, Hmac, XcHMAC);
    NUE_XBOX_CRYPTO(k, Rc4Key, XcRC4Key);
    NUE_XBOX_CRYPTO(k, Rc4Crypt, XcRC4Crypt);
}

}  // namespace nue::legacy::xbox::system::xc
