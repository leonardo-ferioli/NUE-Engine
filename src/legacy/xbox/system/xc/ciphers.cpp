// DES and triple DES: 0 is DES with a table of 128 bytes, any other number is triple DES with three keys and three tables. What a word that is neither 0 nor 1 does as the
// operation was measured on a console: DES of one block encrypts, the other three decrypt.
#include "xc/des.hpp"
#include "xc/xc.hpp"

#include <bit>
#include <cstring>

namespace nue::legacy::xbox::system::xc {
namespace {

constexpr uint32_t kDes = 0, kDecrypt = 0, kEncrypt = 1;

// The lowest bit of each byte makes the number of ones odd.
void XcDESKeyParity(X86Context& ctx, uint32_t key, uint32_t bytes) {
    uint8_t* const p = Kernel::of(ctx).ptr<uint8_t>(key);
    for (uint32_t n = 0; n < bytes; ++n) p[n] = uint8_t((p[n] & 0xFE) | (std::popcount(uint32_t(p[n] >> 1)) % 2 ? 0 : 1));
}
void XcKeyTable(X86Context& ctx, uint32_t cipher, uint32_t table, uint32_t key) {
    Kernel& k = Kernel::of(ctx);
    for (uint32_t n = 0; n < (cipher == kDes ? 1u : 3u); ++n) des_key(k.ptr<DesTable>(table)[n], k.ptr<uint8_t>(key) + n * kDesKey);
}

void block(uint32_t cipher, const DesTable* table, uint8_t* out, const uint8_t* in, bool encrypt) {
    if (cipher == kDes) des_crypt(*table, out, in, encrypt);
    else des3_crypt(table, out, in, encrypt);
}
void XcBlockCrypt(X86Context& ctx, uint32_t cipher, uint32_t out, uint32_t in, uint32_t table, uint32_t operation) {
    Kernel& k = Kernel::of(ctx);
    block(cipher, k.ptr<DesTable>(table), k.ptr<uint8_t>(out), k.ptr<uint8_t>(in), cipher == kDes ? operation != kDecrypt : operation == kEncrypt);
}
// Whole blocks: a length between two of them counts as the longer one, and the title has the memory for it. `feedback` is the block before the first, and afterwards the last
// encrypted one, so that the next call goes on where this one ended.
void XcBlockCryptCBC(X86Context& ctx, uint32_t cipher, uint32_t bytes, uint32_t out, uint32_t in, uint32_t table, uint32_t operation, uint32_t feedback) {
    Kernel& k = Kernel::of(ctx);
    const DesTable* const t = k.ptr<DesTable>(table);
    uint8_t *to = k.ptr<uint8_t>(out), *const chain = k.ptr<uint8_t>(feedback);
    const uint8_t* from = k.ptr<uint8_t>(in);
    for (uint32_t n = bytes / kDesBlock + (bytes % kDesBlock ? 1 : 0); n; --n, to += kDesBlock, from += kDesBlock) {
        uint8_t data[kDesBlock];
        std::memcpy(data, from, sizeof data);
        if (operation == kEncrypt) {
            for (uint32_t i = 0; i < kDesBlock; ++i) data[i] ^= chain[i];
            block(cipher, t, to, data, true);
            std::memcpy(chain, to, kDesBlock);
        } else {
            uint8_t plain[kDesBlock];
            block(cipher, t, plain, data, false);
            for (uint32_t i = 0; i < kDesBlock; ++i) to[i] = uint8_t(plain[i] ^ chain[i]);
            std::memcpy(chain, data, kDesBlock);
        }
    }
}
}  // namespace

void add_ciphers(Kernel& k) {
    NUE_XBOX_CRYPTO(k, DesKeyParity, XcDESKeyParity);
    NUE_XBOX_CRYPTO(k, KeyTable, XcKeyTable);
    NUE_XBOX_CRYPTO(k, BlockCrypt, XcBlockCrypt);
    NUE_XBOX_CRYPTO(k, BlockCryptCbc, XcBlockCryptCBC);
}

}  // namespace nue::legacy::xbox::system::xc
