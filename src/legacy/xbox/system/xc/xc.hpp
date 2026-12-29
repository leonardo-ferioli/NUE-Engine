// For the files of this folder: what they share, and the list of them. The algorithms are plain functions over host memory (sha1.hpp, des.hpp, big_numbers.hpp); the exports
// around them take the title's addresses. No key is in any of these files.
#pragma once
#include "kernel.hpp"

#include <array>
#include <cstdint>

namespace nue::legacy::xbox::system::xc {

// The functions a title may replace, in the order of the table it gives to XcUpdateCrypto.
enum class Slot : uint32_t {
    ShaInit, ShaUpdate, ShaFinal, Rc4Key, Rc4Crypt, Hmac, PkEncPublic, PkDecPrivate, PkGetKeyLen, VerifyPkcs1Signature, ModExp, DesKeyParity, KeyTable, BlockCrypt, BlockCryptCbc,
    CryptService, Count
};
inline constexpr uint32_t kSlots = uint32_t(Slot::Count);

struct Functions {
    std::array<uint32_t, kSlots> replaced{};                // guest addresses; 0: the kernel's own
    std::array<uint32_t, kSlots> original{};                // guest addresses of the kernel's own, for a title that wants to go on using them
};

// What the import table leads to: the function that the title put in this place, or the kernel's. All arguments are 32-bit words.
template <Slot Place, auto Function> struct Replaceable;
template <Slot Place, class R, class... A, R (*Function)(X86Context&, A...)> struct Replaceable<Place, Function> {
    static R call(X86Context& ctx, A... arguments) {
        const uint32_t own = Kernel::of(ctx).state<Functions>().replaced[uint32_t(Place)];
        if (!own) return Function(ctx, arguments...);
        return R(x86::call_guest(ctx, own, {arguments...}));
    }
};
template <uint32_t Ordinal, Slot Place, auto Function> void provide(Kernel& k, const char* name) {
    k.bridge.exports().add<Ordinal, &Replaceable<Place, Function>::call>();
    k.state<Functions>().original[uint32_t(Place)] = k.bridge.exports().callback(&x86::host_function<Function>, name);
}
// NUE_XBOX_CRYPTO(k, ShaInit, XcSHAInit): the function XcSHAInit of this file is the export of that name, in the place ShaInit of the table.
#define NUE_XBOX_CRYPTO(kernel, place, function) \
    ::nue::legacy::xbox::system::xc::provide<::nue::legacy::xbox::loader::ordinal_of(#function), ::nue::legacy::xbox::system::xc::Slot::place, &function>(kernel, #function)

void add_hashes(Kernel& k);         // hashes.cpp       SHA-1, HMAC, RC4
void add_ciphers(Kernel& k);        // ciphers.cpp      DES, triple DES
void add_public_keys(Kernel& k);    // public_keys.cpp  RSA
void add_vector(Kernel& k);         // vector.cpp       XcUpdateCrypto, XcCryptService

}  // namespace nue::legacy::xbox::system::xc
