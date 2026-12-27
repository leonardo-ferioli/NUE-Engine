// What a port learns of an exception that no handler takes: what it was and where, who was asked, and who had called. The console stops with a bug check there.
#include "seh/instruction.hpp"
#include "seh/seh.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

namespace nue::legacy::xbox::system::seh {
namespace {

const char* name_of(uint32_t code) {
    switch (code) {
    case kAccessViolation: return "access violation";
    case kIllegalInstruction: return "illegal instruction";
    case kPrivilegedInstruction: return "an interrupt without a handler";
    case kNoncontinuableException: return "a handler continued what cannot be continued";
    case kInvalidDisposition: return "a handler gave an answer that is none";
    case kUnwind: return "unwinding";
    case kBadStack: return "a frame outside of the stack";
    case kInvalidUnwindTarget: return "unwinding to a frame that is not there";
    case kArrayBounds: return "index out of bounds";
    case kDivideByZero: return "divide by zero";
    case kIntegerOverflow: return "integer overflow";
    case kBreakpoint: return "breakpoint";
    case kSingleStep: return "single step";
    case kCxxThrow: return "C++ throw";
    default: return code >= kFloatDenormal && code <= kFloatUnderflow ? "floating point" : nullptr;
    }
}

// A word on the stack that is the address behind a call in the title's code.
bool behind_a_call(X86Context& ctx, uint32_t address) {
    Kernel& k = Kernel::of(ctx);
    const loader::Xbe& x = k.bridge.image().xbe();
    if (address - x.base >= x.image_size || address - x.base < 8 || !k.memory().mapped(address - 7, 7)) return false;
    if (*k.ptr<uint8_t>(address - 5) == 0xE8) {
        uint32_t distance;
        std::memcpy(&distance, k.ptr<uint8_t>(address - 4), 4);
        if (ctx.functions->find(address + distance)) return true;
    }
    for (uint32_t bytes = 2; bytes <= 7; ++bytes) {
        const Instruction i = read_instruction(ctx, address - bytes);
        if (i.opcode == 0xFF && i.digit == 2 && i.bytes == bytes) return true;
    }
    return false;
}
std::vector<uint32_t> return_addresses(X86Context& ctx, uint32_t from) {
    constexpr uint32_t kWords = 4096;
    constexpr size_t kMost = 32;
    std::vector<uint32_t> all;
    Kernel& k = Kernel::of(ctx);
    const Stack stack = stack_of(ctx);
    for (uint32_t n = 0, at = (from + 3) & ~3u; n < kWords && at >= stack.low && at < stack.high && all.size() < kMost; ++n, at += 4) {
        const uint32_t v = *k.ptr<uint32_t>(at);
        if (behind_a_call(ctx, v)) all.push_back(v);
    }
    return all;
}

void log_frames(X86Context& ctx) {
    Kernel& k = Kernel::of(ctx);
    const Stack stack = stack_of(ctx);
    uint32_t frame = block_of(ctx).ExceptionList;
    for (int n = 0; n < 64 && !stack.ends(frame); ++n) {
        if (!stack.holds(frame)) return k.bridge.log("  frame " + hex(frame) + ", which is not on the stack (" + hex(stack.low) + " to " + hex(stack.high) + ")");
        const Frame f = *k.ptr<Frame>(frame);
        const std::string own = k.bridge.exports().describe(f.Handler);
        k.bridge.log("  frame " + hex(frame) + ", handler " + hex(f.Handler) + (own.empty() ? "" : " (" + own + ")"));
        frame = f.Next;
    }
}
}  // namespace

std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof(text), "%08X", unsigned(v));
    return text;
}
std::string describe(const ExceptionRecord& record) {
    const char* name = name_of(record.Code);
    return "exception " + hex(record.Code) + (name ? std::string(" (") + name + ")" : std::string());
}

void unhandled(X86Context& ctx, uint32_t record, const Context& context, const std::string& why) {
    Kernel& k = Kernel::of(ctx);
    const ExceptionRecord& r = *k.ptr<ExceptionRecord>(record);
    k.bridge.log("xbox: " + describe(r) + " at " + hex(r.Address) + ": " + why);
    std::string parameters;
    for (uint32_t n = 0; n < r.Parameters && n < 15; ++n) parameters += " " + hex(r.Information[n]);
    if (!parameters.empty()) k.bridge.log("  parameters" + parameters);
    k.bridge.log("  eax " + hex(context.Eax) + " ebx " + hex(context.Ebx) + " ecx " + hex(context.Ecx) + " edx " + hex(context.Edx) + " esi " + hex(context.Esi) + " edi " + hex(context.Edi) + " ebp " +
                 hex(context.Ebp) + " esp " + hex(context.Esp) + " eip " + hex(context.Eip));
    for (uint32_t n = 0, at = r.Record; n < 8 && at && k.memory().mapped(at, sizeof(ExceptionRecord)); ++n) {
        const ExceptionRecord& outer = *k.ptr<ExceptionRecord>(at);
        k.bridge.log("  because of " + describe(outer) + " at " + hex(outer.Address));
        at = outer.Record;
    }
    log_frames(ctx);
    std::string callers;
    for (const uint32_t a : return_addresses(ctx, context.Esp)) callers += " " + hex(a);
    if (!callers.empty()) k.bridge.log("  return addresses on the stack:" + callers);
    throw x86::GuestFault(r.Address, describe(r) + ": " + why + (callers.empty() ? "" : "; return addresses on the stack:" + callers));
}

}  // namespace nue::legacy::xbox::system::seh
