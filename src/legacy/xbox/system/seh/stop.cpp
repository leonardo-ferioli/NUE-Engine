// The title gives up. A console stops or starts again; here the run ends as a fault with what the title said.
#include "seh/seh.hpp"

namespace nue::legacy::xbox::system::seh {
namespace {
std::string text_at(X86Context& ctx, uint32_t address) {
    Kernel& k = Kernel::of(ctx);
    std::string s;
    for (; address && s.size() < 512 && k.memory().mapped(address); ++address) {
        const char c = *k.ptr<char>(address);
        if (!c) break;
        s += c;
    }
    return s;
}
[[noreturn]] void stop(X86Context& ctx, const std::string& why) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t back = *k.ptr<uint32_t>(ctx.esp.u32);
    k.bridge.log("xbox: " + why + " (called from " + hex(back) + ")");
    throw x86::GuestFault(back, why);
}
}  // namespace

void KeBugCheckEx(X86Context& ctx, uint32_t code, uint32_t p1, uint32_t p2, uint32_t p3, uint32_t p4) {
    stop(ctx, "the title stops the console: bug check " + hex(code) + " (" + hex(p1) + ", " + hex(p2) + ", " + hex(p3) + ", " + hex(p4) + ")");
}
void KeBugCheck(X86Context& ctx, uint32_t code) { KeBugCheckEx(ctx, code, 0, 0, 0, 0); }

// The name of a function, what it had to be, and more words about it. Each may be missing.
void RtlRip(X86Context& ctx, uint32_t name, uint32_t expression, uint32_t message) {
    std::string why = "the title stops the console";
    for (const uint32_t part : {name, expression, message}) if (part) why += ": " + text_at(ctx, part);
    stop(ctx, why);
}

// For a debugger, which a retail console does not have: the title goes on.
void RtlAssert(X86Context& ctx, uint32_t expression, uint32_t file, uint32_t line, uint32_t message) {
    std::string text = "xbox: assertion failed: " + text_at(ctx, expression) + " (" + text_at(ctx, file) + ", line " + std::to_string(line) + ")";
    if (message) text += ": " + text_at(ctx, message);
    Kernel::of(ctx).bridge.log(text);
}

}  // namespace nue::legacy::xbox::system::seh
