// Who called: along the frames that ebp links. A function without such a frame is passed over, as on the console.
#include "seh/seh.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace nue::legacy::xbox::system::seh {
namespace {
constexpr uint32_t kMostFrames = 128;                       // RtlCaptureStackBackTrace asks for fewer than this
constexpr uint32_t kLowestCode = 64u << 10;

// The return address of the kernel function that is running comes first: it would have saved ebp just below, and linked its frame that way.
uint32_t walk(X86Context& ctx, uint32_t* out, uint32_t count) {
    Kernel& k = Kernel::of(ctx);
    const Stack stack = stack_of(ctx);
    uint32_t at = ctx.esp.u32 - 4, next = ctx.ebp.u32, back = *k.ptr<uint32_t>(ctx.esp.u32), n = 0;
    while (n < count) {
        if (back < kLowestCode || back == x86::kReturnToHost || (back > stack.low && back < stack.high)) break;
        out[n++] = back;
        if (next <= at || next < stack.low || next >= stack.high || stack.high - next < 8) break;       // frames go up the stack
        at = next;
        next = *k.ptr<uint32_t>(at);
        back = *k.ptr<uint32_t>(at + 4);
    }
    return n;
}
}  // namespace

uint32_t RtlWalkFrameChain(X86Context& ctx, Guest<uint32_t> callers, uint32_t count, uint32_t) {
    Kernel& k = Kernel::of(ctx);
    count = std::min(count, 1u << 16);
    std::vector<uint32_t> found(count);
    const uint32_t n = walk(ctx, found.data(), count);
    if (!n || !k.memory().mapped(callers.address, 4 * n)) return 0;             // the kernel guards itself here
    std::copy_n(found.begin(), n, k.ptr(callers));
    return n;
}

uint16_t RtlCaptureStackBackTrace(X86Context& ctx, uint32_t skip, uint32_t count, Guest<uint32_t> trace, Guest<uint32_t> hash) {
    Kernel& k = Kernel::of(ctx);
    if (uint64_t(skip) + count + 1 >= kMostFrames) return 0;
    std::array<uint32_t, kMostFrames> found;
    const uint32_t n = walk(ctx, found.data(), skip + count);
    if (n <= skip) return 0;
    touch(ctx, trace.address, 4 * (n - skip), true);
    uint32_t sum = 0;
    for (uint32_t i = skip; i < n; ++i) { k.ptr(trace)[i - skip] = found[i]; sum += found[i]; }
    if (hash) {
        touch(ctx, hash.address, 4, true);
        *k.ptr(hash) = sum;
    }
    return uint16_t(n - skip);
}

// Who called the function that asks, and who called that one.
void RtlGetCallersAddress(X86Context& ctx, Guest<uint32_t> address, Guest<uint32_t> caller) {
    Kernel& k = Kernel::of(ctx);
    std::array<uint32_t, 3> found{};
    walk(ctx, found.data(), 3);
    if (address) { touch(ctx, address.address, 4, true); *k.ptr(address) = found[1]; }
    if (caller) { touch(ctx, caller.address, 4, true); *k.ptr(caller) = found[2]; }
}

// The registers as they are at the call, but esp, ebp and eip as they will be when the function that calls returns, which it reads from that function's frame. ContextFlags,
// the floating-point area and the upper halves of the selectors stay as they were.
void RtlCaptureContext(X86Context& ctx, Guest<Context> context) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t frame = ctx.ebp.u32;
    touch(ctx, context.address, sizeof(Context), true);
    touch(ctx, frame, 8, false);
    Context& c = *k.ptr(context);
    c.Edi = ctx.edi.u32;
    c.Esi = ctx.esi.u32;
    c.Ebx = ctx.ebx.u32;
    c.Edx = ctx.edx.u32;
    c.Ecx = ctx.ecx.u32;
    c.Eax = ctx.eax.u32;
    c.EFlags = ctx.eflags | 2;
    c.SegCs = (c.SegCs & 0xFFFF0000u) | ctx.seg[1];
    c.SegSs = (c.SegSs & 0xFFFF0000u) | ctx.seg[2];
    c.Ebp = *k.ptr<uint32_t>(frame);
    c.Eip = *k.ptr<uint32_t>(frame + 4);
    c.Esp = frame + 8;
}

}  // namespace nue::legacy::xbox::system::seh
