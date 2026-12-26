#include "nue_legacy/x86/resume.hpp"

#include "nue_legacy/x86/calls.h"

#include <vector>

namespace nue::legacy::x86 {

// The setjmp calls whose activation still runs, oldest first. An activation that returned leaves its records behind; they go when a new one is noted at the same place
// of the stack or below it.
struct SetjmpRecords {
    struct Record { uint32_t return_address, esp; const X86Activation* owner; uint32_t entry_esp; };
    std::vector<Record> list;
};

void x86_note_setjmp(X86Context& ctx, uint32_t return_address, uint32_t esp_after, const X86Activation& self) {
    if (!ctx.setjmps) ctx.setjmps = new SetjmpRecords;
    std::vector<SetjmpRecords::Record>& list = ctx.setjmps->list;
    while (!list.empty() && list.back().entry_esp < self.entry_esp) list.pop_back();                      // deeper activations: they are over
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].entry_esp == self.entry_esp && (list[i].owner != &self || list[i].return_address == return_address)) list.erase(list.begin() + ptrdiff_t(i--));
    list.push_back({return_address, esp_after, &self, self.entry_esp});
}
void x86_forget_setjmps(X86Context& ctx) { delete ctx.setjmps; ctx.setjmps = nullptr; }

void x86_call_slow(X86Context& ctx, uint8_t* base, uint32_t target) {
    const FunctionTable::Entry* e = ctx.functions->find(target);
    if (!e) return ctx.machine->unknown_call(ctx, target);
    if (e->kind == kFunctionPlain) return e->function(ctx, base);
    X86Resume r;
    r.target = target;
    r.frame = ctx.ebp.u32;
    for (unsigned i = 0; i < 8; ++i) r.r[i] = ctx.r[i];
    if (ctx.setjmps)                                                                                        // longjmp restored esp before it jumped here
        for (const SetjmpRecords::Record& s : ctx.setjmps->list)
            if (s.return_address == target && s.esp == ctx.esp.u32) r.owner = s.owner;
    throw r;
}

void x86_resume(X86Context& ctx, uint8_t* base, X86Resume r, const X86Activation& self) {
    for (;;) {
        for (unsigned i = 0; i < 8; ++i) ctx.r[i] = r.r[i];
        const FunctionTable::Entry* e = ctx.functions->find(r.target);
        if (!e) return ctx.machine->unknown_call(ctx, r.target);
        try {
            return e->function(ctx, base);
        } catch (const X86Resume& again) {
            if (!self.owns(again)) throw;
            r = again;
        }
    }
}

}  // namespace nue::legacy::x86
