// Code: calls to where no function begins, code that arrives in memory, and `trapa`.
#include "nue_legacy/dreamcast/bridge/machine.hpp"

#include "code_watch.hpp"
#include "nue/core.h"
#include "reports.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast {

namespace {
constexpr uint32_t kTra = 0xFF000020u, kExpevt = 0xFF000024u;      // registers of the processor: the number of the trap, times 4, and which exception it was
constexpr uint32_t kExceptionTrap = 0x160;
constexpr bool main_memory(uint32_t address) { return address < 0xE0000000u && physical(address) >> 26 == 3; }
}  // namespace

void Machine::missing(Context& ctx, uint8_t* base) {
    if (functions_.enter(ctx, base)) return;
    if (catalogue_.arrive(ctx.pc) && functions_.enter(ctx, base)) return;
    if (nowhere_ && nowhere_(nowhere_user_, ctx, base, ctx.pc)) return;
    nowhere(ctx);
}

void Machine::nowhere(const Context& ctx) {
    const sh::CodeSection* around = nullptr;
    for (const sh::CodeSection* s : catalogue_.known()) {
        if (((ctx.pc - s->address) & functions_.mask()) >= s->size) continue;
        if (!around || functions_.holds(*s)) around = s;
    }
    if (!around)
        sh::fatal("dreamcast: the program went to %08X (pr %08X), and none of the %u sections that were translated has that address", ctx.pc, ctx.pr, unsigned(catalogue_.known().size()));
    const uint32_t offset = (ctx.pc - around->address) & functions_.mask();
    if (functions_.holds(*around))
        sh::fatal("dreamcast: the program went to %08X (pr %08X), %X bytes into section %s, where the translation has neither a function nor a label: add the address to the seeds of the recompiler", ctx.pc, ctx.pr,
                  offset, around->name);
    sh::fatal("dreamcast: the program went to %08X (pr %08X), %X bytes into where section %s would be, but memory holds other code: a program that was not translated, or one that changed its own", ctx.pc, ctx.pr, offset,
              around->name);
}

// A transfer has its range. All of memory is the sign for an emptied instruction cache (dreamcast/system writes it so when a program sets CCR.ICI).
void Machine::wrote_code(uint32_t address, uint32_t bytes) {
    if (bytes >= kRamBytes) return watch_->emptied();
    if (!bytes || !main_memory(address)) return;
    const uint32_t offset = address & (kRamBytes - 1), first = std::min(bytes, kRamBytes - offset);
    watch_->arrived(kRam + offset, first);
    if (first < bytes) watch_->arrived(kRam, bytes - first);
}

// `ocbwb` and `ocbp` bring a line to where the instruction cache can read it. `ocbi` throws one away: what the program wrote there was not meant to last.
void Machine::cache(Context&, uint32_t address, sh::CacheOp op) {
    if (op != sh::CacheOp::invalidate && main_memory(address)) watch_->written_back(kRam + (address & (kRamBytes - 1)));
}

void Machine::trapa(Context& ctx, uint8_t* base, uint32_t pc, unsigned number) {
    if (trap_ && trap_(trap_user_, ctx, base, number)) return;
    if ((ctx.sr & sh::kSrBl) && reports_->traps.first(pc))
        nue_log_write(NUE_LOG_WARN, "dreamcast.bridge", nullptr, 0, "trapa #%u at %08X while exceptions are blocked: the console would start again", number, unsigned(pc));
    write_chip(kTra, uint64_t(number) << 2, 4);
    write_chip(kExpevt, kExceptionTrap, 4);
    sh::enter_trap<sh::Profile::sh4, Memory>(ctx, base, number);
}

}  // namespace nue::legacy::dreamcast
