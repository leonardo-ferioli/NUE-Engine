// runtime_header of a Dreamcast program (nue_sh_recomp): its memory, and how it waits.
#pragma once

#include "nue_legacy/dreamcast/guest.hpp"

#define SH_MEMORY ::nue::legacy::dreamcast::Memory

// A loop that only looks at memory again. The time goes to the next event, as everywhere, and the turns of the loop cost nothing: when a run ends in the middle of the wait (Machine::run_until), the loop is taken up again
// later and still sees the next event at its own time. So a program that is run frame by frame is the same program as one that is run at once, to the cycle.
#ifndef SH_IDLE
#define SH_IDLE(at, cost) { if (ctx.cycles < ctx.yield_at) ctx.cycles = ctx.yield_at; SH_CHECKPOINT(at, 0) }
#endif
