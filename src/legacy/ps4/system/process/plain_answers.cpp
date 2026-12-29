// Small libraries that a title calls and that have little to say here: libSceCoredump, libSceOpenPsId.
#include "process/functions.hpp"

#include <atomic>
#include <cstring>

namespace nue::legacy::ps4::system::process {
namespace {

// The function a title wants to be called when it crashes, to add its own data to the console's report. There is no such report: x64::fatal says what happened and the process ends.
std::atomic<uint64_t> g_crash_handler{0};
constexpr int32_t kWrongParameter = static_cast<int32_t>(0x81180000u), kNotRegistered = static_cast<int32_t>(0x81180001u), kAlreadyRegistered = static_cast<int32_t>(0x81180002u),
                  kNotInHandler = static_cast<int32_t>(0x81180003u);

}  // namespace

int32_t sceCoredumpRegisterCoredumpHandler(uint64_t handler, uint64_t stack_bytes, uint64_t) {
    if (!handler || stack_bytes >= 0x20000000) return kWrongParameter;
    uint64_t none = 0;
    return g_crash_handler.compare_exchange_strong(none, handler) ? 0 : kAlreadyRegistered;
}
int32_t sceCoredumpUnregisterCoredumpHandler() { return g_crash_handler.exchange(0) ? 0 : kNotRegistered; }
int32_t only_in_the_handler() { return kNotInHandler; }

// A number that says which console this is, for each publisher another one. The same in every copy of the program: nothing of the machine or its user is in it.
int32_t sceKernelGetOpenPsId(uint8_t* out) {
    constexpr uint8_t kNobody[16] = {'N', 'U', 'E', 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1};
    if (!out) return kernel_error(kEINVAL);
    std::memcpy(out, kNobody, sizeof kNobody);
    return 0;
}

}  // namespace nue::legacy::ps4::system::process
