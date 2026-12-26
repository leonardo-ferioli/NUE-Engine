// The families of instructions of nue_x64_recomp. Each one is a file of its own that registers a function per mnemonic; nothing else knows what is inside.
// A new family: its file, its line here and in families.cpp.
#pragma once
#include "emitter.h"

namespace nue::x64recomp {

void register_integer(Registry& r);       // emit_integer.cpp
void register_bits(Registry& r);          // emit_bits.cpp
void register_control(Registry& r);       // emit_control.cpp
void register_string(Registry& r);        // emit_string.cpp
void register_atomic(Registry& r);        // emit_atomic.cpp
void register_sse_scalar(Registry& r);    // emit_sse_scalar.cpp
void register_sse_packed(Registry& r);    // emit_sse_packed.cpp
void register_avx(Registry& r);           // emit_avx.cpp
void register_x87(Registry& r);           // emit_x87.cpp
void register_mmx(Registry& r);           // emit_mmx.cpp
void register_system(Registry& r);        // emit_system.cpp

void register_all_families();    // families.cpp: once, before the first instruction is emitted

}  // namespace nue::x64recomp
