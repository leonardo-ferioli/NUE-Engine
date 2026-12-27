// Code that nobody translated, in a program that was translated: a port that wants it interpreted, and not the program stopped at its address, says so in the `missing` of its host. Nothing does it by itself.
//
//   void missing(Context& ctx, uint8_t* base) override {
//       if (table_.enter(ctx, base)) return;                              a label inside a function
//       if (catalogue_.arrive(ctx.pc) && table_.enter(ctx, base)) return; a program that was loaded
//       interp::fall_back(interpreter_, table_, ctx, base);
//   }
//
// To its caller this is a function like any other: it returns when the code that it began with returns, and ctx.pc says where to. Inside, calls are followed; what is in the table is called, the host's functions too, and
// comes back here. A place where translated code goes on, but where no function begins, is left to the frames that wait (function_table.hpp), as generated code leaves it. All state is in ctx and in guest memory: whenever
// this returns too early the run loop goes on from there, so a program that switches tasks or skips returns costs time and never a mistake, and an interrupt whose handler is interpreted gives its host frame back.
#pragma once

#include "nue_legacy/sh/abi.hpp"
#include "nue_legacy/sh/function_table.hpp"
#include "nue_legacy/sh/interp/interpreter.hpp"

namespace nue::legacy::sh::interp {

// From ctx.pc, one instruction at least. `until`: the address that the host waits for, where no code is.
void fall_back(const Interpreter& interpreter, const FunctionTable& table, Context& ctx, uint8_t* base, uint32_t until = kHostReturn);

}  // namespace nue::legacy::sh::interp
