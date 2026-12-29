// RSA with the kernel's keys: a header, then the key's numbers, each the lowest byte first and with room at its top. A result is as wide as the key and 8 bytes more, which
// are zeros when the modulus has as many bits as the header says. Nothing here looks at paddings but XcVerifyPKCS1Signature.
#include "xc/big_numbers.hpp"
#include "xc/xc.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::xc {
namespace {

struct RsaKey { uint32_t magic, key_bytes, bits, data_bytes, exponent; };       // behind it: the modulus; data_bytes is the number of the modulus' last byte
static_assert(sizeof(RsaKey) == 20);
constexpr uint32_t kPublic = 0x31415352, kPrivate = 0x32415352;                 // "RSA1", "RSA2"
constexpr uint32_t kMostBits = 16384;                       // a key that says more is none; the console hangs with it

uint32_t words_of(uint32_t bits) { return (bits + 31) / 32 + 2; }

// The key at an address, or null with a line in the log.
const RsaKey* key_at(Kernel& k, uint32_t address, uint32_t magic) {
    const RsaKey* const key = k.ptr<RsaKey>(address);
    if (key->magic != magic) return nullptr;
    if (key->bits - 1 >= kMostBits) {
        k.log_once("xbox: an RSA key at " + Kernel::hex(address) + " of " + std::to_string(key->bits) + " bits");
        return nullptr;
    }
    return key;
}
const uint8_t* numbers(const RsaKey* key) { return reinterpret_cast<const uint8_t*>(key + 1); }

// 1, or 0 when the key is none.
uint32_t XcPKEncPublic(X86Context& ctx, uint32_t public_key, uint32_t in, uint32_t out) {
    Kernel& k = Kernel::of(ctx);
    const RsaKey* const key = key_at(k, public_key, kPublic);
    if (!key) return 0;
    const uint32_t words = words_of(key->bits);
    const Number modulus = number(numbers(key), words);
    if (is_zero(modulus)) return 0;
    store(power(number(k.ptr<uint8_t>(in), words), {key->exponent}, modulus), k.ptr<uint8_t>(out), words);
    return 1;
}

// By way of the two primes, whose numbers are half as long: a quarter of the work. A key that comes without them is used with its private exponent; the console gives a wrong
// result then.
uint32_t XcPKDecPrivate(X86Context& ctx, uint32_t private_key, uint32_t in, uint32_t out) {
    Kernel& k = Kernel::of(ctx);
    const RsaKey* const key = key_at(k, private_key, kPrivate);
    if (!key) return 0;
    const uint32_t words = words_of(key->bits), room = std::min(key->key_bytes, kMostBits / 8 + 8), half_words = std::min((key->bits / 2 + 31) / 32 + 1, room / 8);
    const uint8_t* const at = numbers(key);
    const Number modulus = number(at, words), data = number(k.ptr<uint8_t>(in), words);
    if (is_zero(modulus)) return 0;
    const auto half = [&](uint32_t which) { return number(at + room + which * (room / 2), half_words); };
    const Number p = half(0), q = half(1), dp = half(2), dq = half(3), coefficient = half(4);
    Number result;
    if (is_zero(p) || is_zero(q)) {
        result = power(data, number(at + room + 5 * (room / 2), words), modulus);
    } else {
        const Number a = power(data, dp, p), b = power(data, dq, q), low = remainder(b, p);
        const Number apart = compare(a, low) >= 0 ? difference(a, low) : difference(sum(a, p), low);
        result = sum(b, product(q, remainder(product(apart, coefficient), p)));
    }
    store(result, k.ptr<uint8_t>(out), words);
    return 1;
}

uint32_t XcPKGetKeyLen(X86Context& ctx, uint32_t key) { return Kernel::of(ctx).ptr<RsaKey>(key)->key_bytes; }

// PKCS #1, block type 1, over a SHA-1 digest. The signature is a number like the others, so everything is backwards: the digest, the name of its algorithm (with an empty
// parameter, without one, or no name at all), a zero, FF up to the top, 1, 0.
constexpr uint8_t kNameWithNull[] = {0x14, 0x04, 0x00, 0x05, 0x1A, 0x02, 0x03, 0x0E, 0x2B, 0x05, 0x06, 0x09, 0x30, 0x21, 0x30};
constexpr uint8_t kName[] = {0x14, 0x04, 0x1A, 0x02, 0x03, 0x0E, 0x2B, 0x05, 0x06, 0x07, 0x30, 0x1F, 0x30};
constexpr uint32_t kDigest = 20;

bool is_signature_of(const std::vector<uint8_t>& block, const uint8_t* digest) {
    if (block.size() < kDigest + 3 || block.back() != 0 || block[block.size() - 2] != 1) return false;
    for (uint32_t n = 0; n < kDigest; ++n) if (block[n] != digest[kDigest - 1 - n]) return false;
    const auto padded_from = [&](size_t at) {               // a zero, then FF up to the 1
        if (at + 2 >= block.size() || block[at] != 0) return false;
        return std::all_of(block.begin() + std::ptrdiff_t(at) + 1, block.end() - 2, [](uint8_t b) { return b == 0xFF; });
    };
    const auto named = [&](const uint8_t* name, size_t bytes) {
        return kDigest + bytes <= block.size() && std::memcmp(block.data() + kDigest, name, bytes) == 0 && padded_from(kDigest + bytes);
    };
    return named(kNameWithNull, sizeof kNameWithNull) || named(kName, sizeof kName) || padded_from(kDigest);
}
uint8_t XcVerifyPKCS1Signature(X86Context& ctx, uint32_t signature, uint32_t public_key, uint32_t digest) {
    Kernel& k = Kernel::of(ctx);
    const RsaKey* const key = key_at(k, public_key, kPublic);
    if (!key) return 0;
    const uint32_t words = words_of(key->bits), bytes = std::min((key->bits + 7) / 8, words * 4);
    const Number modulus = number(numbers(key), words);
    if (is_zero(modulus)) return 0;
    std::vector<uint8_t> block(words * 4);                  // of the signature only its own bytes: something else may lie behind it
    std::memcpy(block.data(), k.ptr<uint8_t>(signature), bytes);
    store(power(number(block.data(), words), {key->exponent}, modulus), block.data(), words);
    block.resize(bytes);
    return is_signature_of(block, k.ptr<uint8_t>(digest));
}

// a = b ^ c mod d, all of `words` words. 1; 0 when d is 0.
uint32_t XcModExp(X86Context& ctx, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t words) {
    Kernel& k = Kernel::of(ctx);
    const Number modulus = number(k.ptr<uint8_t>(d), words);
    if (is_zero(modulus)) return 0;
    store(power(number(k.ptr<uint8_t>(b), words), number(k.ptr<uint8_t>(c), words), modulus), k.ptr<uint8_t>(a), words);
    return 1;
}
}  // namespace

void add_public_keys(Kernel& k) {
    NUE_XBOX_CRYPTO(k, PkEncPublic, XcPKEncPublic);
    NUE_XBOX_CRYPTO(k, PkDecPrivate, XcPKDecPrivate);
    NUE_XBOX_CRYPTO(k, PkGetKeyLen, XcPKGetKeyLen);
    NUE_XBOX_CRYPTO(k, VerifyPkcs1Signature, XcVerifyPKCS1Signature);
    NUE_XBOX_CRYPTO(k, ModExp, XcModExp);
}

}  // namespace nue::legacy::xbox::system::xc
