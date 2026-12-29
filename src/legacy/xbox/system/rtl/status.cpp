// The error of Win32 for a status of the kernel: what GetLastError gives a title after a call that failed.
#include "rtl/rtl.hpp"

#include <span>

namespace nue::legacy::xbox::system::rtl {
namespace {

struct StatusRange { uint32_t first; std::span<const uint32_t> errors; };
#include "rtl/status_table.inc"
constexpr uint32_t kNoError = 317;                              // ERROR_MR_MID_NOT_FOUND

uint32_t error_of(uint32_t status) {
    if (status & 0x20000000) return status;                     // of an application: its own number
    if (status >> 28 == 0xD) status &= ~0x10000000u;            // a status of NT dressed as an HRESULT
    for (const StatusRange& r : kStatusRanges) if (status - r.first < r.errors.size()) return r.errors[status - r.first];
    if (status >> 16 == 0xC001 || status >> 16 == 0x8007) return status & 0xFFFF;                       // an error of Win32 dressed as a status, or as an HRESULT
    return kNoError;
}
uint32_t RtlNtStatusToDosError(X86Context& ctx, NtStatus status) {
    if (!status) return 0;
    const uint32_t error = error_of(uint32_t(status));
    if (error == kNoError) Kernel::of(ctx).log_once("xbox: RtlNtStatusToDosError: there is no error for " + Kernel::hex(uint32_t(status)));
    return error;
}
}  // namespace

void add_status(Exports& e) { NUE_XBOX_EXPORT(e, RtlNtStatusToDosError); }

}  // namespace nue::legacy::xbox::system::rtl
