// The walk. It follows the kernel of Windows, from which this console's comes, as public descriptions tell it: every handler runs under a frame of the kernel's own, so that an
// exception inside the handler, or an unwind that it asks for, finds that frame first and learns whose handler was running.
#include "seh/seh.hpp"

#include <algorithm>

namespace nue::legacy::xbox::system::seh {
namespace {
struct OwnFrame { uint32_t Next, Handler, Asked, Found; };  // Asked: the frame whose handler runs. Found: what `dispatcher` points at
constexpr uint32_t kRoom = 2048;                            // record, context, own frame, and something for the handler
constexpr uint32_t kInterruptStack = 64u << 10;             // at most

// False: nobody took it, or the chain leaves the stack.
bool ask(X86Context& ctx, uint32_t record, uint32_t context) {
    Kernel& k = Kernel::of(ctx);
    ExceptionRecord& r = *k.ptr<ExceptionRecord>(record);
    const Stack stack = stack_of(ctx);
    const uint32_t own = k.state<Handlers>().exception;
    uint32_t nested = 0, most = (stack.high - stack.low) / uint32_t(sizeof(Frame));      // no more frames than that, or they go round in a circle
    for (uint32_t frame = block_of(ctx).ExceptionList; !stack.ends(frame); frame = k.ptr<Frame>(frame)->Next) {
        if (!stack.holds(frame) || !most--) { r.Flags |= kStackInvalid; return false; }
        uint32_t found = 0;
        const uint32_t answer = call_handler(ctx, own, record, frame, context, found);
        if (frame == nested) { r.Flags &= ~uint32_t(kNestedCall); nested = 0; }          // from here on the frames were not asked about the outer exception
        if (answer == kContinueSearch) continue;
        if (answer == kNestedException) { r.Flags |= kNestedCall; nested = std::max(nested, found); continue; }
        if (answer != kContinueExecution) raise_status(ctx, kInvalidDisposition, r.Address, {r.Address, ctx.esp.u32}, record);
        if (r.Flags & kNoncontinuable) raise_status(ctx, kNoncontinuableException, r.Address, {r.Address, ctx.esp.u32}, record);
        return true;
    }
    return false;
}
}  // namespace

Kpcr& block_of(X86Context& ctx) { return *Kernel::of(ctx).ptr<Kpcr>(ctx.fs_base); }

Stack stack_of(X86Context& ctx) {
    const Kpcr& b = block_of(ctx);
    if (!Kernel::of(ctx).processor().in_interrupt()) return {b.StackLimit, b.StackBase, 0, 0};
    const uint32_t esp = ctx.esp.u32;
    return {esp, esp + kInterruptStack, b.StackLimit, b.StackBase};
}
uint32_t take(X86Context& ctx, uint32_t bytes) {
    ctx.esp.u32 = (ctx.esp.u32 - bytes) & ~15u;
    return ctx.esp.u32;
}

// A handler that raises again and again, or that says "continue" to what cannot be continued, uses up the stack; the console stops there as well.
void need_room(X86Context& ctx, uint32_t record) {
    Kernel& k = Kernel::of(ctx);
    const Kpcr& b = block_of(ctx);
    const uint32_t esp = ctx.esp.u32;
    if (k.processor().in_interrupt() || esp < b.StackLimit || esp > b.StackBase || esp - b.StackLimit >= kRoom) return;
    const ExceptionRecord& r = *k.ptr<ExceptionRecord>(record);
    const ExceptionRecord* first = &r;
    for (int n = 0; n < 10000 && first->Record && k.memory().mapped(first->Record, sizeof(ExceptionRecord)); ++n) first = k.ptr<ExceptionRecord>(first->Record);
    throw x86::GuestFault(r.Address, describe(r) + ": the thread's stack has no room for a handler (esp " + hex(esp) + ", it ends at " + hex(b.StackLimit) + "); it began with " +
                                         describe(*first) + " at " + hex(first->Address));
}

uint32_t call_handler(X86Context& ctx, uint32_t own_handler, uint32_t record, uint32_t frame, uint32_t context, uint32_t& found) {
    Kernel& k = Kernel::of(ctx);
    Kpcr& b = block_of(ctx);
    const uint32_t esp = ctx.esp.u32, own = take(ctx, sizeof(OwnFrame));
    OwnFrame& o = *k.ptr<OwnFrame>(own);
    o = {b.ExceptionList, own_handler, frame, 0};
    b.ExceptionList = own;
    const uint32_t answer = x86::call_guest(ctx, k.ptr<Frame>(frame)->Handler, {record, frame, context, own + uint32_t(offsetof(OwnFrame, Found))});
    found = o.Found;
    b.ExceptionList = o.Next;
    ctx.esp.u32 = esp;
    return answer;
}
// The handlers of those frames. An exception inside a handler: the frames up to the one whose handler was running were asked before.
uint32_t nested_exception(X86Context& ctx, Guest<ExceptionRecord> record, uint32_t frame, uint32_t, Guest<uint32_t> dispatcher) {
    Kernel& k = Kernel::of(ctx);
    if (k.ptr(record)->Flags & (kUnwinding | kExitUnwind)) return kContinueSearch;
    *k.ptr(dispatcher) = k.ptr<OwnFrame>(frame)->Asked;
    return kNestedException;
}
// An unwind that comes upon another one: that one had got as far as this frame, whose handler has had its turn.
uint32_t nested_unwind(X86Context& ctx, Guest<ExceptionRecord> record, uint32_t frame, uint32_t, Guest<uint32_t> dispatcher) {
    Kernel& k = Kernel::of(ctx);
    if (!(k.ptr(record)->Flags & (kUnwinding | kExitUnwind))) return kContinueSearch;
    *k.ptr(dispatcher) = k.ptr<OwnFrame>(frame)->Asked;
    return kCollidedUnwind;
}

Place deliver(X86Context& ctx, uint32_t record, Place from, uint32_t context_flags) {
    Kernel& k = Kernel::of(ctx);
    need_room(ctx, record);
    const uint32_t context = take(ctx, sizeof(Context));
    Context& c = *k.ptr<Context>(context);
    capture(ctx, c, from, context_flags);
    const Context original = c;
    ctx.eflags &= ~uint32_t(x86::X86_DF);                   // the title's code expects it clear
    const uint32_t chain = block_of(ctx).ExceptionList;
    if (!ask(ctx, record, context)) {
        const bool bad = (k.ptr<ExceptionRecord>(record)->Flags & kStackInvalid) != 0;
        unhandled(ctx, record, original, bad ? "the chain of frames leaves the thread's stack before a handler takes it" : "no handler takes it");
    }
    block_of(ctx).ExceptionList = chain;
    return restore(ctx, c, original);
}

}  // namespace nue::legacy::xbox::system::seh
