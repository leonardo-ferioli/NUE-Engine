// What the modules of the PSP agree on. Only declarations: a module that includes this links none of the others.
//
// A PSP program reaches the system only through imported functions, each named by a library and a number (NID, the first four bytes of the SHA-1 of its name). So the layer is a set of libraries, as on Xbox
// One, and no device register exists for it. Every module offers its libraries as tables (Library), and the bridge binds a program's imports to them.
#pragma once

#include "nue_legacy/mips/abi.hpp"
#include "nue_legacy/mips/clock.hpp"

#include <span>

namespace nue::legacy::psp {

using Context = mips::AllegrexContext;

inline constexpr uint64_t kClock = 222000000;             // guest time (mips::Clock) counts cycles of the processor at its usual speed
inline constexpr uint64_t kMicrosecond = 222;
inline constexpr uint32_t kScratchpad = 0x00010000, kScratchpadBytes = 0x4000, kVram = 0x04000000, kVramBytes = 0x200000, kRam = 0x08000000, kUserMemory = 0x08800000, kFirstModule = 0x08804000;

// Guest memory. Bit 30 is the uncached view and bit 31 the kernel's view of the same bytes: programs use the first all the time (display lists, frame buffers).
struct Memory {
    static constexpr bool big_endian = false;
    static constexpr bool has_devices = false;
    static constexpr uint32_t code_mask = 0x0FFFFFFFu;
    static constexpr uint32_t fold(uint32_t a) { return a & 0x3FFFFFFFu; }
    static constexpr bool is_device(uint32_t) { return false; }
};
// VRAM repeats every 2 MiB up to 0x047FFFFF, and programs read the depth buffer through a repeat. `fold` leaves that alone (it costs an operation in every access); the memory of the repeats is committed, so
// that a stray access does not fault, and the graphics module writes into them what a program reads there. Host code takes an address apart with these.
inline constexpr bool in_vram(uint32_t a) { return (a & 0x3F800000u) == kVram; }
inline constexpr uint32_t vram_offset(uint32_t a) { return a & (kVramBytes - 1); }
struct Env { using Context = psp::Context; using Memory = psp::Memory; static constexpr mips::Abi abi = mips::Abi::eabi32; };

// A function that programs import. In a module:
//     static const Export kCtrl[] = { {0x6A2774F3, "sceCtrlSetSamplingCycle", &mips::guest_function<Env, &set_sampling_cycle>}, ... };
//     const Library& ctrl_library() { static const Library l{"sceCtrl", kCtrl}; return l; }
struct Export { uint32_t nid; const char* name; mips::Function<Context>* function; };
struct Library { const char* name; std::span<const Export> exports; };

// Objects that host functions find through ctx.services: mips::service<Kernel>(ctx, kKernel). A module's own object is put there by whoever builds the console.
enum Service : unsigned { kMachine, kKernel, kIo, kModules, kDisplay, kGe, kAudio, kSas, kAtrac, kMedia, kFont, kCtrl, kNet, kUtility, kUserService = 24, kServiceCount = 32 };

// Interrupts that a program can put handlers on (sceKernelRegisterSubIntrHandler).
enum Interrupt : unsigned { kIntrAudio = 10, kIntrGe = 25, kIntrVBlank = 30 };

// Results. 0 and positive values are success. Programs test these exact numbers; the rest are beside the code that returns them.
enum Error : uint32_t {
    kErrorIllegalArgument = 0x800200D2, kErrorNoMemory = 0x80020190, kErrorIllegalPriority = 0x80020193, kErrorIllegalStackSize = 0x80020194, kErrorUnknownThread = 0x80020198, kErrorUnknownSema = 0x80020199,
    kErrorUnknownEventFlag = 0x8002019A, kErrorDormant = 0x800201A2, kErrorNotDormant = 0x800201A4, kErrorCannotWait = 0x800201A7, kErrorWaitTimeout = 0x800201A8, kErrorWaitCancelled = 0x800201A9,
    kErrorReleaseWait = 0x800201AA, kErrorSemaZero = 0x800201AD, kErrorEventFlagCondition = 0x800201AF, kErrorWaitDeleted = 0x800201B5, kErrorIllegalAddress = 0x800200D3
};

// A place where guest threads wait for something that a module makes happen: a vertical blank, a sound buffer that was taken, a display list that ended, a pad sample.
class WaitQueue {
public:
    WaitQueue() = default;
    WaitQueue(const WaitQueue&) = delete;
    WaitQueue& operator=(const WaitQueue&) = delete;
    void* first = nullptr;                                 // the kernel's; nobody else looks
};

// What the kernel does for the other modules (implemented by psp/system). Everything runs on the machine's one host thread.
class Kernel {
public:
    virtual ~Kernel() = default;
    virtual mips::Clock& clock() = 0;
    uint64_t microseconds() { return clock().now() / kMicrosecond; }                          // since the program started

    // The calling guest thread waits in `queue` until wake(), at most `timeout_us` microseconds (UINT64_MAX: for ever). Other guest threads run meanwhile. `callbacks`: the ...CB form, which runs the thread's
    // callbacks while it waits. Returns what wake() was given, or kErrorWaitTimeout.
    virtual uint32_t wait(Context& ctx, WaitQueue& queue, uint64_t timeout_us, bool callbacks) = 0;
    virtual void wake(WaitQueue& queue, uint32_t result, bool all) = 0;                       // the first waiter, or all. A more urgent thread runs at the next point where the running one can stop
    virtual bool can_wait() const = 0;                                                          // false inside an interrupt handler, or with dispatch or interrupts suspended: kErrorCannotWait

    // Runs the handlers that the program registered for this interrupt, and with `function` given, that guest function, as an interrupt: soon, on the running thread's back.
    virtual void interrupt(unsigned number, unsigned sub) = 0;
    virtual void interrupt_call(unsigned number, uint32_t function, uint32_t a0, uint32_t a1, uint32_t a2) = 0;
    // Tells a callback of the program (sceKernelCreateCallback) that something happened.
    virtual void notify_callback(int32_t callback_id, uint32_t argument) = 0;

    // Calls a guest function now, on the calling guest thread, and returns its v0: callbacks that a library makes from inside one of its functions (sceMpeg's ring buffer, sceFont's memory).
    virtual uint32_t call(Context& ctx, uint32_t function, std::span<const uint32_t> arguments) = 0;

    // Guest memory for a module's own use, from the user partition like the system's libraries take theirs. 0: none left.
    virtual uint32_t allocate(uint32_t bytes, const char* name) = 0;
    virtual void release(uint32_t address) = 0;
};

// A guest file opened by its PSP path ("disc0:/PSP_GAME/USRDIR/a.at3"), for the modules that read files themselves (psp/system implements it).
class Files {
public:
    virtual ~Files() = default;
    virtual bool read_file(const char* path, std::vector<uint8_t>* out) = 0;
    virtual int32_t open(const char* path) = 0;                                               // negative: an error
    virtual int64_t size(int32_t file) = 0;
    virtual uint32_t read(int32_t file, uint64_t offset, void* out, uint32_t bytes) = 0;
    virtual void close(int32_t file) = 0;
};

}  // namespace nue::legacy::psp
