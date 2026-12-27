// The parts of the system layer. Each folder has a file exports.cpp with its table of functions and add_<folder>(), which hands it to the bridge (add_library) and fills in
// what the part answers of Services. Nothing else is seen from outside a folder, except the headers named here.
//
//   threads/pthread.hpp   the thread object; who waits, and for what     sync/, files/, process/ and the fibers use it
//   memory/memory.hpp     what a range of the title's memory is          process/ (stacks, images) and the save data library use it
#pragma once
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/system/system.hpp"

namespace nue::legacy::ps4::system {

// ---- libkernel (and libScePosix: the same functions under their POSIX names)
void add_time(Services& s);          // time/       clocks, sleeping, dates                                       libkernel, libScePosix, libSceRtc
void add_memory(Services& s);        // memory/     direct and flexible memory, mmap, queries, pools              libkernel
void add_threads(Services& s);       // threads/    pthreads: threads, attributes, keys, mutexes, conditions, rwlocks, barriers, once
void add_sync(Services& s);          // sync/       semaphores, event flags, event queues, umtx
void add_files(Services& s);         // files/      descriptors, directories, stat, asynchronous operations, paths of the guest
void add_process(Services& s);       // process/    parameters, modules at run time, sysmodule, errno, random numbers, the console's model, system calls, what libc imports
void add_exceptions(Services& s);    // exceptions/ signal handlers and sceKernelRaiseException, setjmp's friends
// ---- other system libraries
void add_fiber(Services& s);         // fiber/      libSceFiber, libSceUlt
void add_libc(Services& s);          // libc/       libSceLibcInternal: the system's own C library, which other modules import
void add_service(Services& s);       // service/    libSceSystemService, libSceUserService
void add_save_data(Services& s);     // save_data/  libSceSaveData and its dialog
void add_app(Services& s);           // app/        libSceAppContent, libScePlayGo, libSceGameLiveStreaming and what else answers "nothing to do"
void add_dialogs(Services& s);       // dialogs/    libSceCommonDialog, libSceMsgDialog, libSceErrorDialog, libSceImeDialog, libSceIme
void add_media(Services& s);         // media/      libSceAvPlayer, libSceVideodec, libScePngDec, libSceJpegDec, libSceZlib
void add_font(Services& s);          // font/       libSceFont, libSceFontFt, libSceFreeTypeOt

}  // namespace nue::legacy::ps4::system
