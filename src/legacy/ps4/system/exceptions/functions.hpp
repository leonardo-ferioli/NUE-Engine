// The functions a title calls, by the files that have them. The host's headers have functions and macros called sigaction, sigemptyset and so on: ours have names of their own.
#pragma once
#include "exceptions/types.hpp"
#include "nue_legacy/ps4/bridge/abi.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"

#include <cstdint>

namespace nue::legacy::ps4::system { struct Timespec; }

namespace nue::legacy::ps4::system::exceptions {

// ---- actions.cpp
int32_t sceKernelInstallExceptionHandler(int32_t signal, uint64_t handler);
int32_t sceKernelRemoveExceptionHandler(int32_t signal);
int32_t set_action(int32_t signal, const Action* fresh, Action* old);       // sigaction
uint64_t set_handler(int32_t signal, uint64_t handler);                     // signal
int32_t set_interrupts(int32_t signal, int32_t interrupts);                 // siginterrupt

// ---- raise.cpp
int32_t sceKernelRaiseException(uint64_t thread, int32_t signal);
int32_t raise_here(int32_t signal);                                         // raise
int32_t kill_process(int32_t process, int32_t signal);                      // kill
int32_t queue_signal(int32_t process, int32_t signal, uint64_t value);      // sigqueue
int32_t kill_thread(uint64_t thread, int32_t signal);                       // pthread_kill

// ---- mask.cpp
extern SignalSet g_interrupting;                                            // _sigintr
int32_t set_mask(int32_t how, const SignalSet* fresh, SignalSet* old);      // sigprocmask
int32_t set_thread_mask(int32_t how, const SignalSet* fresh, SignalSet* old);                                // pthread_sigmask: the error itself
int32_t pending_signals(SignalSet* out);                                    // sigpending
int32_t set_signal_stack(const SignalStack* fresh, SignalStack* old);       // sigaltstack
int32_t block_old(uint32_t mask);                                           // sigblock
int32_t set_mask_old(uint32_t mask);                                        // sigsetmask
int32_t empty_set(SignalSet* set);
int32_t fill_set(SignalSet* set);
int32_t add_to_set(SignalSet* set, int32_t signal);
int32_t remove_from_set(SignalSet* set, int32_t signal);
int32_t is_in_set(const SignalSet* set, int32_t signal);
int32_t is_signal_return(const uint64_t* where);                            // _is_signal_return

// ---- wait.cpp
int32_t suspend_until_signal(const SignalSet* mask);                        // sigsuspend
int32_t wait_for_signal(const SignalSet* wanted, int32_t* out);             // sigwait: the error itself
int32_t wait_for_information(const SignalSet* wanted, SignalInfo* out);     // sigwaitinfo
int32_t wait_with_limit(const SignalSet* wanted, SignalInfo* out, const Timespec* limit);                    // sigtimedwait

}  // namespace nue::legacy::ps4::system::exceptions
