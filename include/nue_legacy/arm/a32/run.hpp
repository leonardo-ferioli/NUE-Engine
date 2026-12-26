// Running recompiled 32-bit code from the host's side: starting it, calling it, processor modes and exceptions.
//
//   A32Core core(host);                                    // a context with its cache and its stack of waiting calls
//   core.c.code = &code; core.c.r[13] = stack_top;
//   a32_run(core.c, base, entry, kA32HostKey);             // until the guest arrives at that key, or leaves
//   uint32_t r = a32_call(core.c, base, function, {1, 2}); // a guest function with its arguments, on the context as it is
#pragma once
#include "nue_legacy/arm/a32/module.hpp"

#include <initializer_list>
#include <memory>

namespace nue::legacy::arm {

// A key that no code has: where a guest function that the host called returns to.
inline constexpr uint32_t kA32HostKey = 0xEFFFFFF0;

// See A32Host. A console copies it and changes what it answers itself.
const A32Host& a32_default_host();
const char* a32_stop_name(A32Stop why);

// A context and the memory it needs. `depth`: how many guest calls can wait at once. When they are too many the host stack is dropped and the guest goes on from where
// it is, which takes a program whose return addresses are all entries (option landings = "all"); otherwise it stops with a sentence.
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

// Runs the guest from `key` until it is at `until` with nothing of this run waiting. False: it is elsewhere for good. Either somebody asked to leave (a32_leave), or a
// call below this one waits for the address it went to; the host function that called must then return at once without touching the context.
bool a32_run(A32Context& c, uint8_t* base, uint32_t key, uint32_t until);
// A guest function by the procedure call standard: four words in r0 to r3, the rest on the stack. Returns r0 (r1 is in the context). r4 to r11 and the stack are as
// before; r0 to r3, r12, r14 and the flags are not. When the guest left, 0 and c.leaving != 0.
uint32_t a32_call(A32Context& c, uint8_t* base, uint32_t key, std::initializer_list<uint32_t> arguments = {});
// The guest is to end (exit, a thread that ends): every function returns, and the outermost a32_run gives false. a32_stay() makes the context usable again.
inline void a32_leave(A32Context& c) { c.leaving = 2; }
inline void a32_stay(A32Context& c) { c.leaving = 0; }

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
