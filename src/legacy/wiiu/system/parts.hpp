// The parts of this module, one folder and one package each. system.cpp calls them in this order when the system is created; a part gives its tables to the runtime.
// Several of them add functions to the same library, coreinit: a table adds to the ones before it. Until its package is written a part is a file add_<part>.cpp in its
// folder that does nothing: the package puts its own in that file's place. The guest's printf is ppc::format_guest (include/nue_legacy/ppc/format.hpp).
#pragma once
#include "nue_legacy/wiiu/system/system.hpp"

#include <array>

namespace nue::legacy::wiiu {

void add_threads(Runtime& runtime, const SystemDesc& desc);      // threads/   coreinit: threads, mutexes, conditions, semaphores, events, message queues, alarms, time, interrupts
void add_memory(Runtime& runtime, const SystemDesc& desc);       // memory/    coreinit: heaps, memory ranges, cache, dynamic loading, the compiler's run time, reports, system information
void add_files(Runtime& runtime, const SystemDesc& desc);        // files/     coreinit: FS; nn_save
void add_apps(Runtime& runtime, const SystemDesc& desc);         // apps/      proc_ui, sysapp, nn_act, erreula, swkbd, zlib125, h264, the rest of nn_* that is no network

// ---- what the parts need of each other, by the folder that has it
// memory/: on the main thread before anything of the game runs: the heaps (the program's __preinit_user, or the default ones), the allocators of OSDynLoad, the hooks of
// the compiler's run time.
void preinit_memory(Runtime& runtime);
// memory/: a thread has ended: its blocks of thread-local data go. `thread` is its OSThread.
void release_thread_data(uint32_t thread);
// apps/: System::request_exit() and background(): what ProcUIProcessMessages and the queue of system messages say next. From any thread.
void procui_request_exit();
void procui_background(bool on);

// threads/: the I/O thread that coreinit keeps on every core for the program, and its message queue. Files answer through it. add_threads() gives the real one, tests a
// made-up one.
class AppIo {
public:
    virtual ~AppIo() = default;
    virtual uint32_t queue(uint32_t core) = 0;                                               // the OSMessageQueue that OSGetDefaultAppIOQueue returns there
    virtual bool send(uint32_t queue, const std::array<uint32_t, 4>& message, bool wait) = 0;      // OSSendMessage to any queue, from any thread of the host. false: full
    virtual void call(uint32_t core, std::function<void(PPCContext750& ctx)> run) = 0;       // on that thread, in order with its messages
};
void set_app_io(AppIo* io);
AppIo& app_io();                                                 // stops with a text when there is none

}  // namespace nue::legacy::wiiu
