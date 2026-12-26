// The parts of this module, one folder and one package each. system.cpp calls them in this order when the system is created; a part gives its tables to the runtime.
// Several of them add functions to the same library, coreinit: a table adds to the ones before it.
#pragma once
#include "nue_legacy/wiiu/system/system.hpp"

namespace nue::legacy::wiiu {

void add_threads(Runtime& runtime, const SystemDesc& desc);      // threads/   coreinit: threads, mutexes, conditions, semaphores, events, message queues, alarms, time, interrupts
void add_memory(Runtime& runtime, const SystemDesc& desc);       // memory/    coreinit: heaps, memory ranges, cache, dynamic loading, the compiler's run time, reports, system information
void add_files(Runtime& runtime, const SystemDesc& desc);        // files/     coreinit: FS; nn_save
void add_apps(Runtime& runtime, const SystemDesc& desc);         // apps/      proc_ui, sysapp, nn_act, erreula, swkbd, zlib125, the rest of nn_* that is no network

// The text of a printf of the guest, for reports and dialogs (memory/format.cpp). `Next` reads arguments: VarArgs750 or VaList750.
std::string format_guest(uint8_t* base, const char* format, ppc::VarArgs750 arguments);
std::string format_guest(uint8_t* base, const char* format, ppc::VaList750 arguments);

}  // namespace nue::legacy::wiiu
