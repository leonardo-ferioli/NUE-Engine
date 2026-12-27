#include "nue_legacy/x86/resume.hpp"

#include "nue_legacy/x86/calls.h"

#include <algorithm>
#include <cstdio>
#include <utility>
#include <vector>

namespace nue::legacy::x86 {

struct SetjmpRecords {
    struct Record { uint32_t return_address, esp; const X86Activation* owner; };
    std::vector<Record> list;                               // of activations that still run, the last one noted last
    std::vector<uint32_t> places;                           // every return address that was ever noted: only longjmp goes there
    uint32_t entering = 0;                                  // x86_resume is calling this place
    const X86Activation* by = nullptr;                      // for this activation
};

namespace {
SetjmpRecords& records(X86Context& ctx) {
    if (!ctx.setjmps) ctx.setjmps = new SetjmpRecords;
    return *ctx.setjmps;
}

// A longjmp after the function that called setjmp returned, or with a stack pointer that no call of setjmp left.
[[noreturn]] void nowhere(X86Context& ctx, uint32_t target) {
    char text[112];
    std::snprintf(text, sizeof(text), "longjmp goes on here with esp %08X, and no function that is still running called setjmp there", unsigned(ctx.esp.u32));
    ctx.machine->trap(ctx, target, text);
}
}  // namespace

void x86_note_setjmp(X86Context& ctx, uint32_t return_address, uint32_t esp_after, const X86Activation& self) {
    SetjmpRecords& s = records(ctx);
    if (std::find(s.places.begin(), s.places.end(), return_address) == s.places.end()) s.places.push_back(return_address);
    for (const SetjmpRecords::Record& r : s.list) if (r.owner == &self && r.return_address == return_address && r.esp == esp_after) return;
    s.list.push_back({return_address, esp_after, &self});
}
void x86_forget_setjmps(X86Context& ctx) { delete ctx.setjmps; ctx.setjmps = nullptr; }
void x86_forget_setjmps(X86Context& ctx, const X86Activation& self) {
    if (ctx.setjmps) std::erase_if(ctx.setjmps->list, [&](const SetjmpRecords::Record& r) { return r.owner == &self; });
}

void x86_call_slow(X86Context& ctx, uint8_t* base, uint32_t target) {
    const FunctionTable::Entry* e = ctx.functions->find(target);
    if (!e) return ctx.machine->unknown_call(ctx, target);
    if (e->kind == kFunctionPlain) return e->function(ctx, base);
    X86Resume r;
    r.target = target;
    r.frame = ctx.ebp.u32;
    for (unsigned i = 0; i < 8; ++i) r.r[i] = ctx.r[i];
    if (const SetjmpRecords* s = ctx.setjmps) {             // longjmp restored esp before it jumped here
        for (const SetjmpRecords::Record& n : s->list) if (n.return_address == target && n.esp == ctx.esp.u32) r.owner = n.owner;       // the last one is the innermost
        if (!r.owner && std::find(s->places.begin(), s->places.end(), target) != s->places.end()) nowhere(ctx, target);
    }
    throw r;
}

void x86_resume(X86Context& ctx, uint8_t* base, X86Resume r, const X86Activation& self) {
    const X86SetjmpScope noted{ctx, self};                  // by the code of the places
    for (;;) {
        for (unsigned i = 0; i < 8; ++i) ctx.r[i] = r.r[i];
        const FunctionTable::Entry* e = ctx.functions->find(r.target);
        if (!e) return ctx.machine->unknown_call(ctx, r.target);
        SetjmpRecords& s = records(ctx);
        s.entering = r.target;
        s.by = &self;
        try {
            return e->function(ctx, base);
        } catch (const X86Resume& again) {
            if (!self.owns(again)) throw;
            r = again;
        }
    }
}

// Only asked by functions that read it first thing: whatever stands here for this very place is the call that x86_resume makes now.
const X86Activation* x86_resumed(X86Context& ctx, uint32_t place) {
    SetjmpRecords* const s = ctx.setjmps;
    if (!s || !s->by || s->entering != place) return nullptr;
    return std::exchange(s->by, nullptr);
}

void x86_enter_place(X86Context& ctx, uint8_t* base, uint32_t place) {
    const X86Activation self{ctx.esp.u32};
    X86Resume r;
    r.target = place;
    for (unsigned i = 0; i < 8; ++i) r.r[i] = ctx.r[i];
    x86_resume(ctx, base, r, self);
}

}  // namespace nue::legacy::x86
