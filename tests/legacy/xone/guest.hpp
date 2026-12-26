// Guest functions written by hand, in the shape the recompiler gives them.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

namespace guest {
using namespace nue::legacy::xone;

inline void push(X64Context& c, uint64_t v) { c.r[RSP] -= 8; std::memcpy(reinterpret_cast<void*>(c.r[RSP]), &v, 8); }
inline void call(X64Context& c, uint64_t target) { push(c, 0x1234567); bridge::call(c, target); }
inline void ret(X64Context& c) { c.r[RSP] += 8; }

// A guest function out of a C++ callable without state: guest::function<[](X64Context& c) { ... }>() is its address.
template <auto F> void body(X64Context& c) { F(c); ret(c); }
template <auto F> uint64_t function() { static const uint64_t address = bridge::add_host(&body<F>, "guest function"); return address; }
}  // namespace guest
