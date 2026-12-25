// Libraries of which a title uses one or two functions: bcrypt (random numbers) and etwplus (the console's event tracing, which goes nowhere).
#include "com/com_internal.hpp"

#include <algorithm>
#include <iterator>
#include <random>

namespace nue::legacy::xone::com {
void random_bytes(void* out, size_t bytes) {
    thread_local std::random_device device;                     // the operating system's generator on every host
    auto* p = static_cast<uint8_t*>(out);
    for (size_t i = 0; i < bytes; i += 4) { const uint32_t v = device(); std::memcpy(p + i, &v, std::min<size_t>(4, bytes - i)); }
}
namespace {
int32_t BCryptGenRandom(uint64_t algorithm, void* out, uint32_t bytes, uint32_t flags) {
    if (!out) return int32_t(0xC000000D);                       // STATUS_INVALID_PARAMETER
    if (!algorithm && !(flags & 2)) return int32_t(0xC0000008); // STATUS_INVALID_HANDLE: only BCRYPT_USE_SYSTEM_PREFERRED_RNG goes without one
    random_bytes(out, bytes);
    return 0;
}
uint32_t EtxRegister(const void*, uint64_t* handle) { if (handle) *handle = 1; return 0; }
uint32_t EtxUnregister(uint64_t*) { return 0; }
uint32_t EtxEventWrite() { return 0; }
uint32_t EtxFillCommonFields_v7() { return 0; }                 // describes no field: the event is dropped anyway

const Export kRandom[] = {NUE_XONE_EXPORT("bcrypt.dll", BCryptGenRandom)};
const Export kEvents[] = {
    NUE_XONE_ACCEPTED("etwplus.dll", EtxRegister, "no event leaves the program"), NUE_XONE_ACCEPTED("etwplus.dll", EtxUnregister, ""),
    NUE_XONE_ACCEPTED("etwplus.dll", EtxEventWrite, "no event leaves the program"), NUE_XONE_ACCEPTED("etwplus.dll", EtxFillCommonFields_v7, ""),
};
}  // namespace
void add_small() { add_library("bcrypt.dll", kRandom, std::size(kRandom)); add_library("etwplus.dll", kEvents, std::size(kEvents)); }
void add_exports() { add_strings(); add_objects(); add_small(); }
}  // namespace nue::legacy::xone::com
