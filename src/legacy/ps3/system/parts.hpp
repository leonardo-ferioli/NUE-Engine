// The parts of this module, one folder and one package each. system.cpp calls them in this order when the system is created; a part gives its tables to the runtime.
// Until its package is written a part is a file add_<part>.cpp in its folder that adds nothing: the package puts its own in that file's place.
#pragma once
#include "nue_legacy/ps3/system/system.hpp"

namespace nue::legacy::ps3 {

void add_kernel(Runtime& runtime, const SystemDesc& desc);       // kernel/    threads, mutexes, conditions, semaphores, event flags and queues, timers, interrupt tags; Services and KernelQueues
void add_process(Runtime& runtime, const SystemDesc& desc);      // process/   memory, time, process, modules, console; sysPrxForUser
void add_files(Runtime& runtime, const SystemDesc& desc);        // files/     sys_fs, cellFs, cellGame, cellSaveData, cellSysCache
void add_sysutil(Runtime& runtime, const SystemDesc& desc);      // sysutil/   cellSysutil, cellSysmodule, dialogs, cellRtc, cellL10n, image decoders and the rest
void add_media(Runtime& runtime, const SystemDesc& desc);        // media/     cellPamf, cellDmux, cellVdec, cellVpost, cellSail

// sysutil/: an event for the callbacks the game registered (cellSysutilRegisterCallback), delivered at its next cellSysutilCheckCallback. From any thread.
// 0x0101 exit request, 0x0121 and 0x0122 drawing begins and ends, 0x0131 and 0x0132 the system's menu opens and closes. System::request_exit() is the first.
void sysutil_event(uint64_t status, uint64_t parameter);

}  // namespace nue::legacy::ps3
