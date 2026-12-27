#include "seh/seh.hpp"

namespace nue::legacy::xbox::system::seh {
namespace {
constexpr uint32_t kLost = 0xDEADDEAD;                      // in ebx, esi and edi, where the console leaves what its own code had there
}

// Calls the handlers of the frames below `target` once more, with the flag that says why, and takes the frames off the chain. On this console it returns to its caller
// whatever `place` says, with `value` in eax; of the other registers only ebp is as before. Target 0xFFFFFFFF is the end of the chain (a longjmp to where there was no frame);
// 0 takes everything away, and then the thread cannot go on.
uint32_t RtlUnwind(X86Context& ctx, uint32_t target, uint32_t, uint32_t record, uint32_t value) {
    Kernel& k = Kernel::of(ctx);
    Kpcr& b = block_of(ctx);
    const uint32_t esp = ctx.esp.u32, ebp = ctx.ebp.u32, back = *k.ptr<uint32_t>(esp);
    if (record) touch(ctx, record, offsetof(ExceptionRecord, Information), true);
    else {
        record = take(ctx, sizeof(ExceptionRecord));
        *k.ptr<ExceptionRecord>(record) = {kUnwind, 0, 0, back, 0, {}};
    }
    ExceptionRecord& r = *k.ptr<ExceptionRecord>(record);
    r.Flags |= target ? kUnwinding : kUnwinding | kExitUnwind;
    need_room(ctx, record);
    const uint32_t context = take(ctx, sizeof(Context));
    Context& c = *k.ptr<Context>(context);
    capture(ctx, c, {back, esp + 4 + 4 * 4}, kContextFull);
    c.Eax = value;

    const Stack stack = stack_of(ctx);
    const uint32_t own = k.state<Handlers>().unwind;
    const auto refuse = [&](uint32_t status) { raise_status(ctx, status, back, {back, ctx.esp.u32}, record); };
    uint32_t frame = b.ExceptionList;
    while (frame != target && !stack.ends(frame)) {
        if (target && target < frame) refuse(kInvalidUnwindTarget);             // passed: frames go up the stack
        if (!stack.holds(frame)) refuse(kBadStack);
        uint32_t found = 0;
        const uint32_t answer = call_handler(ctx, own, record, frame, context, found);
        if (answer == kCollidedUnwind) {
            if (!stack.holds(found)) refuse(kBadStack);
            frame = found;
        } else if (answer != kContinueSearch) refuse(kInvalidDisposition);
        frame = b.ExceptionList = k.ptr<Frame>(frame)->Next;
    }
    if (frame != target && target != kNoFrame)
        unhandled(ctx, record, c, target ? "RtlUnwind: frame " + hex(target) + " is not on the thread's chain" : "every frame is unwound, and nothing is left to go on with");
    ctx.esp.u32 = esp;
    ctx.ebp.u32 = ebp;
    ctx.ebx.u32 = ctx.esi.u32 = ctx.edi.u32 = kLost;
    return value;
}

}  // namespace nue::legacy::xbox::system::seh
