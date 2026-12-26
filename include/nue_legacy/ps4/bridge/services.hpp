// What the modules of the console ask of each other without depending on each other. Graphics, audio, input and network link the bridge and nothing else of the
// console; the system layer (nue::legacy_ps4_system) fills this in. Without it the defaults below answer: time works, and what needs a kernel says so in the log and
// fails with ENOSYS. A test of one module gives the functions it needs itself.
#pragma once
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/x64/x64_context.h"

#include <cstdint>
#include <string>

namespace nue::legacy::ps4 {

struct KernelEvent {                     // FreeBSD's kevent, as titles read it from sceKernelWaitEqueue
    uint64_t ident;
    int16_t filter;
    uint16_t flags;
    uint32_t fflags;
    uint64_t data;
    uint64_t user;                       // the title's own pointer
};
static_assert(sizeof(KernelEvent) == 32);
enum EventFilter : int16_t { kFilterRead = -1, kFilterWrite = -2, kFilterTimer = -7, kFilterUser = -11, kFilterVideoOut = -13, kFilterGraphics = -14, kFilterHighResolutionTimer = -15 };
enum EventFlag : uint16_t { kEventAdd = 1, kEventDelete = 2, kEventOneShot = 0x10, kEventClear = 0x20 };

// Something that is not a file and has a number among the descriptors all the same: a socket. libkernel's read, write, close, fcntl, select and poll reach it here.
struct Descriptor {
    void* object = nullptr;
    int64_t (*read)(void* object, void* to, uint64_t bytes) = nullptr;                 // how many, or minus an errno
    int64_t (*write)(void* object, const void* from, uint64_t bytes) = nullptr;
    int32_t (*poll)(void* object, int32_t wanted, int64_t timeout_us) = nullptr;       // of 1 readable, 4 writable (8 error, 16 hung up are always told); timeout -1: for ever
    int32_t (*control)(void* object, int32_t command, int64_t argument) = nullptr;     // fcntl: F_GETFL 3, F_SETFL 4
    void (*close)(void* object) = nullptr;
};

struct Services {
    // ---- event queues (libkernel). `queue`: the title's handle. 0 or a kernel error
    int32_t (*add_event)(uint64_t queue, const KernelEvent& event);                    // kEventAdd: from now on trigger_event with this ident and filter wakes the queue
    int32_t (*delete_event)(uint64_t queue, uint64_t ident, int16_t filter);
    void (*trigger_event)(uint64_t ident, int16_t filter, uint32_t fflags, uint64_t data);   // any thread: every queue that has the event. Titles read `data` back
    // ---- time
    uint64_t (*process_time_us)();                                                     // since the title started
    uint64_t (*tsc)();                                                                 // what rdtsc answers: 1.594 GHz on a base console
    void (*sleep_until_us)(uint64_t process_time_us);                                  // in the same units; returns early only for a title that is ending
    // ---- files: "/app0/data.bin" as a path of NUE's virtual file system. False: no such root
    bool (*resolve_path)(const char* guest_path, bool for_writing, std::string& out);
    // ---- descriptors of what is not a file. The number, or minus an errno; false: nobody has that number, or it is a file
    int32_t (*add_descriptor)(const Descriptor& descriptor);
    bool (*find_descriptor)(int32_t number, Descriptor& out);
    void (*remove_descriptor)(int32_t number);                                         // without calling its close
    // ---- the thread's errno, FreeBSD's numbers
    void (*set_errno)(int32_t value);
    int32_t (*get_errno)();
    // ---- the local user, and whether the title is in the background (it gets no input then)
    int32_t (*initial_user)();
    bool (*in_background)();
    // ---- the `syscall` instruction
    void (*system_call)(X64Context& c);
};
const Services& services();
void set_services(const Services& services);            // members left null keep the default. Before the title starts

// Sets errno and returns -1, the way functions with POSIX names fail; or passes a good result on.
int32_t posix_error(int32_t errno_number);

}  // namespace nue::legacy::ps4
