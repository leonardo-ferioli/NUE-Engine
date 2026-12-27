#pragma once
#include "kernel.hpp"

namespace nue::legacy::xbox::system::hal {

// Why the console stops: FIRMWARE_REENTRY, and SystemConfig::on_exit's `reason`.
enum Reason : uint32_t { kHalt = 0, kReboot = 1, kQuickReboot = 2, kDebuggerReboot = 3, kFatalErrorReboot = 4 };

// HAL_SHUTDOWN_REGISTRATION, in the title's memory: a routine(registration) that wants to know before the console stops, to bring its chip to rest.
struct ShutdownRegistration { uint32_t Routine; int32_t Priority; ListEntry Link; };
static_assert(sizeof(ShutdownRegistration) == 16);

// Ends the run, after SystemConfig::on_exit. `notify`: the registered routines run first, the highest priority before the others.
[[noreturn]] void leave(X86Context& ctx, Reason reason, bool notify);

}  // namespace nue::legacy::xbox::system::hal
