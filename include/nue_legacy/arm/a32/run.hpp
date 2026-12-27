// Running recompiled 32-bit code from the host's side: starting it, calling it, processor modes and exceptions.
//
//   A32Core core(host);                                    // a context with its cache and its stack of waiting calls
//   core.c.code = &code; core.c.r[13] = stack_top;
//   a32_run(core.c, base, entry, kA32HostKey);             // until the guest arrives at that key, or leaves
//   uint32_t r = a32_call(core.c, base, function, {1, 2}); // a guest function with its arguments, on the context as it is
//
// How calls nest, what does not, and what a bridge does about it: src/legacy/arm/run/a32/README.md, "What does not nest".
#pragma once
#include "nue_legacy/arm/a32/module.hpp"

#include <cstddef>
#include <initializer_list>
#include <memory>
#include <string>

namespace nue::legacy::arm {

// A key that no code has: where a guest function that the host called returns to.
inline constexpr uint32_t kA32HostKey = 0xEFFFFFF0;

// See A32Host. A console copies it and changes what it answers itself.
const A32Host& a32_default_host();
const char* a32_stop_name(A32Stop why);

// A context and the memory it needs. `depth`: how many guest calls can wait at once. When they are too many the host stack is dropped and the guest goes on from where
// it is, which takes a program whose return addresses are all entries (option landings = "all"); otherwise it stops with a sentence that says who waits. The host's stack
// has to be large enough for them: a32_depth_for().
struct A32Core {
    explicit A32Core(const A32Host& host = a32_default_host(), uint32_t depth = 1u << 16);
    A32Core(const A32Core&) = delete;
    A32Core& operator=(const A32Core&) = delete;
    A32Context c{};
private:
    std::unique_ptr<A32CacheLine[]> cache_;
    std::unique_ptr<A32Frame[]> frames_;
};
void a32_forget(A32Context& c);                         // after a change of its A32Code, or of the memory that `find` compares
// The guest's memory changed where code may be: A32Code::forget, and a32_forget when an answer may be wrong now. For the context of the processor whose code it is.
void a32_wrote_code(A32Context& c, uint32_t address, uint32_t bytes);
// How many calls a host stack takes: 512 bytes for each, which is more than recompiled code needs in a build with optimisation (a32/landing/run.cpp holds it to that), and
// 64 KiB for the host's own functions at the end.
constexpr uint32_t a32_depth_for(size_t stack_bytes) { return stack_bytes > (64u << 10) ? uint32_t((stack_bytes - (64u << 10)) / 512) : 16; }
// For A32Code::compare. `from`: a const A32Context*, whose pages are read; or the base of the arena.
bool a32_read_pages(const void* from, uint32_t address, void* out, uint32_t bytes);
bool a32_read_flat(const void* from, uint32_t address, void* out, uint32_t bytes);

// Runs the guest from `key` until it is at `until` with nothing of this run waiting. False: it is elsewhere for good. Either somebody asked to leave (a32_leave), or a
// call below this one waits for the address it went to; the host function that called must then return at once without touching the context. A C++ exception of the host
// may go through it: the frames of the guest's functions hold nothing, and the context can be used again.
bool a32_run(A32Context& c, uint8_t* base, uint32_t key, uint32_t until);
// A guest function by the procedure call standard: four words in r0 to r3, the rest on the stack. Returns r0 (r1 is in the context). r4 to r11, r15 and the stack are as
// before; r0 to r3, r12, r14 and the flags are not. When the guest did not come back, 0: a host function whose guest may leave by longjmp takes the second form, which
// says so (false), and returns at once then.
uint32_t a32_call(A32Context& c, uint8_t* base, uint32_t key, std::initializer_list<uint32_t> arguments = {});
bool a32_call(A32Context& c, uint8_t* base, uint32_t key, std::initializer_list<uint32_t> arguments, uint32_t& result);
// The guest is to end (exit, a thread that ends): every function returns, and the outermost a32_run gives false. a32_stay() makes the context usable again.
inline void a32_leave(A32Context& c) { c.leaving = 2; }
inline void a32_stay(A32Context& c) { c.leaving = 0; }

// The guest's place while the host runs other code of it in between: an interrupt from `poll`, a callback from `svc`. It waits there like a call, so that a handler which goes
// back there by itself (`subs pc, lr, #4` in the game's own code), or a longjmp out of the callback, arrives here and not in a second copy of the interrupted function.
//
//   void poll(A32Context& c, uint8_t* base) {
//       A32Place place(c);                                              // c.r[15] and c.r[13] are the place
//       const uint32_t link = (c.r[15] & ~1u) + 4;
//       a32_enter_exception(c, kModeIrq, link, c.r[15] & 1);
//       ...                                                             // what the console's firmware does before the handler
//       c.r[14] = kA32HostKey;
//       if (!a32_run(c, base, handler, kA32HostKey)) return;            // the guest is somewhere else, or at the place by itself: c.r[15] says so
//       ...                                                             // and after it
//       a32_exception_return(c, base, link - 4);
//   }
class A32Place {
public:
    explicit A32Place(A32Context& c);
    ~A32Place();
    bool here() const;                                  // the guest is at the place again, with the stack pointer that it had there
    A32Place(const A32Place&) = delete;
    A32Place& operator=(const A32Place&) = delete;
private:
    A32Context& c_;
    uint32_t depth_, key_, sp_;
};
// Somebody waits on this host stack for exactly this place and stack pointer: a call, a place, or the end of a run.
bool a32_awaits(const A32Context& c, uint32_t key, uint32_t sp);

// The calls that wait belong to a host stack. A console that runs several threads of the guest over one context, each on a fiber of its own (Nintendo DS), has one of these
// for each and exchanges them where it switches: a32_change_calls(c, mine, next); fiber_switch(my_fiber, next_fiber). Consoles with a context for each thread need none.
struct A32Calls {
    A32Calls() = default;                               // of the host stack that the context has already
    explicit A32Calls(uint32_t limit);                  // of a new one: a32_depth_for(its bytes)
    std::unique_ptr<A32Frame[]> own;
    A32Frame* frames = nullptr;
    uint32_t depth = 0, limit = 0, end = 0, run = 0, wall = 0;
};
void a32_change_calls(A32Context& c, A32Calls& from, A32Calls& to);        // what the context has goes into `from`, and it gets `to`
bool a32_awaits(const A32Calls& calls, uint32_t key, uint32_t sp);         // the same for a stack that is not running

// ---- for the texts of stops
// What is at an address: a name (A32Host::name), the module, the function around it.
std::string a32_where(A32Context& c, uint32_t address);
// The registers, and the calls that wait, the innermost first; `most` of them, the repetitions of a recursion once. The default host's stops end with it.
std::string a32_backtrace(A32Context& c, uint32_t most = 24);

// ---- the host's floating-point mode, for the ARM11
// c.fpscr = value (`vmsr`), and the host's rounding and flush to zero with it. The default NaN is the host's business only where it has one: vfp.h sees to it elsewhere.
void a32_set_fpscr(A32Context& c, uint32_t value);
// The host in the mode that c.fpscr says, and in its own again at the end: a32_run has one of these around the guest. Processors without floating point leave fpscr at 0,
// which is the mode of the host.
class A32GuestMode {
public:
    explicit A32GuestMode(const A32Context& c);
    ~A32GuestMode();
    A32GuestMode(const A32GuestMode&) = delete;
    A32GuestMode& operator=(const A32GuestMode&) = delete;
private:
    uint64_t control_;
};
// The other way round, inside what answers the guest (svc, poll, a host function): Nintendo 3DS programs run with flush to zero and rounding towards zero, and a mixer or
// a library of the host does not expect that.
class A32HostMode {
public:
    explicit A32HostMode(const A32Context& c);
    ~A32HostMode();
    A32HostMode(const A32HostMode&) = delete;
    A32HostMode& operator=(const A32HostMode&) = delete;
private:
    const A32Context& c_;
};

// What generated code uses through code.h.
bool a32_resume(A32Context& c, uint8_t* base);
void a32_dispatch_miss(A32Context& c, uint8_t* base, uint32_t key);
A32Function a32_find_slow(A32Context& c, uint32_t key);

// ---- the status register. Fields as in msr: 1 control byte, 8 flags byte. In user mode the control byte cannot be changed
uint32_t a32_status(const A32Context& c, bool thumb = false);
void a32_set_status(A32Context& c, uint32_t value, uint32_t fields);
uint32_t a32_saved_status(const A32Context& c);         // of the mode that runs; the status itself in user and system mode, which have none
void a32_set_saved_status(A32Context& c, uint32_t value, uint32_t fields);
uint32_t a32_user_register(const A32Context& c, uint32_t n);                 // ldm and stm with ^
void a32_set_user_register(A32Context& c, uint32_t n, uint32_t value);
// movs pc, lr and its relatives: the status register becomes the saved one, and c.r[15] the target in the state that it says. Then host->exception_return.
void a32_exception_return(A32Context& c, uint8_t* base, uint32_t target);
// What the processor does when it takes one: the mode's bank with r14 = `link` and the saved status register, interrupts off (FIQ too for a FIQ or a reset). The
// console's bridge goes on from there: its firmware's part, then a32_run of the guest's handler. `thumb`: the state of the interrupted code.
void a32_enter_exception(A32Context& c, uint32_t mode, uint32_t link, bool thumb);

}  // namespace nue::legacy::arm
