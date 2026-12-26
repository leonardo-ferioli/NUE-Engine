// The parts of this module, one folder and one package each. system.cpp calls them in this order when the system is created; a part gives its tables to the runtime.
#pragma once
#include "nue_legacy/ps3/system/system.hpp"

namespace nue::legacy::ps3 {

void add_kernel(Runtime& runtime, const SystemDesc& desc);       // kernel/    threads, mutexes, conditions, semaphores, event flags and queues, timers, interrupt tags; Services and KernelQueues
void add_process(Runtime& runtime, const SystemDesc& desc);      // process/   memory, time, process, modules, console; sysPrxForUser
void add_files(Runtime& runtime, const SystemDesc& desc);        // files/     sys_fs, cellFs, cellGame, cellSaveData, cellSysCache
void add_sysutil(Runtime& runtime, const SystemDesc& desc);      // sysutil/   cellSysutil, cellSysmodule, dialogs, cellRtc, cellL10n, image decoders and the rest

}  // namespace nue::legacy::ps3
