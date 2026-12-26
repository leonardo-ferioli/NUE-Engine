// Guest functions written by hand, in the shape the recompiler gives them, and the host program of a test. Include it in one file of the test.
//
//   const uint64_t square = guest::function<[](X64Context& c) { c.r[RAX] = c.r[RDI] * c.r[RDI]; }>();
//   guest::import<int32_t>("libkernel", "sceKernelUsleep", 100u)         calls a function of the layer the way a title does: by its name's NID, through the table
#pragma once
#include "nue_legacy/ps4/bridge/host_program.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

NUE_PS4_HOST_PROGRAM()

namespace guest {
using namespace nue::legacy::ps4;
namespace x64 = nue::legacy::x64;

inline void push(X64Context& c, uint64_t v) { x64_push64(c, v); }
inline void call(X64Context& c, uint64_t target) { push(c, 0x1234567); x64::call(c, target); }

// A guest function out of a C++ callable without state; it returns to its caller when the callable ends.
template <auto F> void body(X64Context& c) { F(c); c.r[RSP] += 8; }
template <auto F> uint64_t function() { static const uint64_t address = x64::add_host(&body<F>, "guest function"); return address; }

inline uint64_t address_of(const char* library, const char* name) { return resolve_import(library, nid_of(name)); }
template <class R, class... A> R import(const char* library, const char* name, A... arguments) { return call_guest<R>(current(), address_of(library, name), arguments...); }

// The text a title stopped with. In a test:  guest::Stops stops;  try { ... } catch (const guest::Stopped& s) { s.text }
struct Stopped { std::string text; };
struct Stops {
    Stops() { x64::set_fatal_handler([](const char* text) { throw Stopped{text}; }); }
    ~Stops() { x64::set_fatal_handler(nullptr); }
};
}  // namespace guest
