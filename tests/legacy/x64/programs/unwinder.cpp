// The unwinder of the PlayStation 4 programs. A title has one linked in or in its C library's module, compiled like the rest of it, so this is guest code: it
// reads the return addresses on the guest's stack and the frame description entries, runs their instructions, asks the functions' personality routines, and
// goes on in the middle of a function by loading the stack pointer and returning. Written from the Itanium C++ ABI and DWARF 4, and only as large as these
// programs need: one image, no frames of signals, no DWARF expressions. What it does not know it stops at.
#include "unwinder.hpp"

extern "C" __attribute__((visibility("hidden"))) const u8 frame_table[];                                   // .eh_frame_hdr, from ps4.ld

extern "C" void capture_registers(Registers* to);        // as they are behind the call
extern "C" void go_on_with(const Registers* from);       // does not come back
__asm__(".text\n .p2align 4\n .type capture_registers, @function\n .hidden capture_registers\n .globl capture_registers\n"
        "capture_registers:\n"
        "  movq %rax, (%rdi)\n  movq %rdx, 8(%rdi)\n  movq %rcx, 16(%rdi)\n  movq %rbx, 24(%rdi)\n  movq %rsi, 32(%rdi)\n  movq %rdi, 40(%rdi)\n"
        "  movq %rbp, 48(%rdi)\n  leaq 8(%rsp), %rax\n  movq %rax, 56(%rdi)\n  movq %r8, 64(%rdi)\n  movq %r9, 72(%rdi)\n  movq %r10, 80(%rdi)\n"
        "  movq %r11, 88(%rdi)\n  movq %r12, 96(%rdi)\n  movq %r13, 104(%rdi)\n  movq %r14, 112(%rdi)\n  movq %r15, 120(%rdi)\n"
        "  movq (%rsp), %rax\n  movq %rax, 128(%rdi)\n  retq\n"
        "  .size capture_registers, . - capture_registers\n"
        " .p2align 4\n .type go_on_with, @function\n .hidden go_on_with\n .globl go_on_with\n"
        "go_on_with:\n"                                  // rdi and the address go below the new top of the stack, where the frames that are left were
        "  movq 56(%rdi), %rax\n  subq $16, %rax\n  movq 40(%rdi), %rcx\n  movq %rcx, (%rax)\n  movq 128(%rdi), %rcx\n  movq %rcx, 8(%rax)\n"
        "  movq %rax, %rsp\n"
        "  movq (%rdi), %rax\n  movq 8(%rdi), %rdx\n  movq 16(%rdi), %rcx\n  movq 24(%rdi), %rbx\n  movq 32(%rdi), %rsi\n  movq 48(%rdi), %rbp\n"
        "  movq 64(%rdi), %r8\n  movq 72(%rdi), %r9\n  movq 80(%rdi), %r10\n  movq 88(%rdi), %r11\n  movq 96(%rdi), %r12\n  movq 104(%rdi), %r13\n"
        "  movq 112(%rdi), %r14\n  movq 120(%rdi), %r15\n  popq %rdi\n  retq\n"
        "  .size go_on_with, . - go_on_with\n");

namespace {

// What the frame description entry of a function says at one address in it.
struct Rule { enum Kind : u8 { Same, AtCfa, CfaPlus, InRegister, Gone } kind; s64 value; };
struct Row { u64 cfa_register; s64 cfa_offset; Rule rules[kRegisters]; };
struct Frame {
    u64 begin = 0, end = 0, data_area = 0, personality = 0, argument_bytes = 0;
    Row row;
};
using Personality = _Unwind_Reason_Code (*)(int version, int actions, u64 exception_class, _Unwind_Exception* exception, _Unwind_Context* context);

// The entry of the function that `address` is in, by the sorted table behind the header. Null: nobody's.
const u8* entry_of(u64 address) {
    const u64 header = reinterpret_cast<u64>(frame_table);
    Tables in(frame_table);
    if (in.number<u32>() != 0x3B031B01) __builtin_trap();                                                 // version 1 and the three forms that a linker writes
    in.number<u32>();
    const u32 count = in.number<u32>();
    const s64 wanted = static_cast<s64>(address - header);
    u32 low = 0, high = count;                           // the last function that begins at `address` or before it
    while (low < high) {
        const u32 middle = low + (high - low) / 2;
        if (Tables(in.at + middle * 8).number<s32>() <= wanted) low = middle + 1; else high = middle;
    }
    return low == 0 ? nullptr : frame_table + Tables(in.at + (low - 1) * 8 + 4).number<s32>();
}

struct Units { u64 code = 1; s64 data = 1; u8 form = 0; };
// The instructions of an entry, up to the one that begins to count behind `address`.
void run(const u8* at, const u8* end, u64 address, u64 place, const Units& units, const Row& first, Frame& f) {
    Row kept[4];
    unsigned depth = 0;
    Row& row = f.row;
    const auto set = [&](u64 n, Rule::Kind kind, s64 value) { if (n < kRegisters) row.rules[n] = {kind, value}; };
    for (Tables in(at); in.at < end;) {
        const u8 code = in.number<u8>(), low = code & 0x3F;
        u64 n = 0;
        switch (code & 0xC0) {
        case 0x40: place += low * units.code; if (place > address) return; continue;
        case 0x80: set(low, Rule::AtCfa, static_cast<s64>(in.uleb()) * units.data); continue;
        case 0xC0: if (low < kRegisters) row.rules[low] = first.rules[low]; continue;
        default: break;
        }
        switch (low) {
        case 0x00: break;
        case 0x01: place = in.address(units.form); if (place > address) return; break;
        case 0x02: place += in.number<u8>() * units.code; if (place > address) return; break;
        case 0x03: place += in.number<u16>() * units.code; if (place > address) return; break;
        case 0x04: place += in.number<u32>() * units.code; if (place > address) return; break;
        case 0x05: n = in.uleb(); set(n, Rule::AtCfa, static_cast<s64>(in.uleb()) * units.data); break;
        case 0x06: n = in.uleb(); if (n < kRegisters) row.rules[n] = first.rules[n]; break;
        case 0x07: set(in.uleb(), Rule::Gone, 0); break;
        case 0x08: set(in.uleb(), Rule::Same, 0); break;
        case 0x09: n = in.uleb(); set(n, Rule::InRegister, static_cast<s64>(in.uleb())); break;
        case 0x0A: if (depth == 4) __builtin_trap(); kept[depth++] = row; break;
        case 0x0B: if (depth == 0) __builtin_trap(); row = kept[--depth]; break;
        case 0x0C: row.cfa_register = in.uleb(); row.cfa_offset = static_cast<s64>(in.uleb()); break;
        case 0x0D: row.cfa_register = in.uleb(); break;
        case 0x0E: row.cfa_offset = static_cast<s64>(in.uleb()); break;
        case 0x11: n = in.uleb(); set(n, Rule::AtCfa, in.sleb() * units.data); break;
        case 0x12: row.cfa_register = in.uleb(); row.cfa_offset = in.sleb() * units.data; break;
        case 0x13: row.cfa_offset = in.sleb() * units.data; break;
        case 0x14: n = in.uleb(); set(n, Rule::CfaPlus, static_cast<s64>(in.uleb()) * units.data); break;
        case 0x15: n = in.uleb(); set(n, Rule::CfaPlus, in.sleb() * units.data); break;
        case 0x2E: f.argument_bytes = in.uleb(); break;
        default: __builtin_trap();                       // an expression
        }
    }
}

// False: `address` is in no function that has an entry.
bool describe(u64 address, Frame& f) {
    const u8* const entry = entry_of(address);
    if (!entry) return false;
    Tables in(entry);
    const u32 length = in.number<u32>();
    const u8* const end = in.at + length;
    Tables shared(in.at - in.number<u32>());
    const u32 shared_length = shared.number<u32>();
    const u8* const shared_end = shared.at + shared_length;
    if (length == 0xFFFFFFFF || shared.number<u32>() != 0) __builtin_trap();
    shared.number<u8>();                                 // the version: the numbers read here are the same in 1 and 3
    const char* letters = reinterpret_cast<const char*>(shared.at);
    shared.at += strlen(letters) + 1;
    Units units;
    units.code = shared.uleb();
    units.data = shared.sleb();
    if (shared.uleb() != kReturn || *letters++ != 'z') __builtin_trap();
    const u64 extra = shared.uleb();
    const u8* const instructions = shared.at + extra;
    u8 data_form = 0xFF;
    f = Frame{};
    for (; *letters; ++letters) {
        if (*letters == 'R') units.form = shared.number<u8>();
        else if (*letters == 'L') data_form = shared.number<u8>();
        else if (*letters == 'P') { const u8 form = shared.number<u8>(); f.personality = shared.address(form); }
        else __builtin_trap();
    }
    f.begin = in.address(units.form);
    f.end = f.begin + in.address(units.form & 0x0F);
    if (address < f.begin || address >= f.end) return false;
    const u64 data_bytes = in.uleb();
    const u8* const own = in.at + data_bytes;
    if (data_form != 0xFF && data_bytes) f.data_area = in.address(data_form);
    for (Rule& r : f.row.rules) r = {Rule::Same, 0};
    run(instructions, shared_end, ~static_cast<u64>(0), 0, units, f.row, f);
    const Row first = f.row;
    run(own, end, address, f.begin, units, first, f);
    return true;
}

// From the registers of a function to those of the one that called it.
void leave(const Frame& f, Registers& r) {
    const Registers before = r;
    if (f.row.cfa_register >= kRegisters) __builtin_trap();
    const u64 cfa = before.r[f.row.cfa_register] + static_cast<u64>(f.row.cfa_offset);
    r.r[kRsp] = cfa;
    for (unsigned n = 0; n < kRegisters; ++n) {
        const Rule& rule = f.row.rules[n];
        switch (rule.kind) {
        case Rule::Same: break;
        case Rule::AtCfa: memcpy(&r.r[n], reinterpret_cast<const void*>(cfa + static_cast<u64>(rule.value)), 8); break;
        case Rule::CfaPlus: r.r[n] = cfa + static_cast<u64>(rule.value); break;
        case Rule::InRegister: r.r[n] = before.r[static_cast<u64>(rule.value) % kRegisters]; break;
        case Rule::Gone: r.r[n] = 0; break;
        }
    }
}

}  // namespace

struct _Unwind_Context { Registers registers; Frame frame; };

namespace {
// The second pass: every function from `context` on cleans up, until one goes on. private_2 says which one takes the exception: by the address of its frame.
_Unwind_Reason_Code clean_up(_Unwind_Context& context, _Unwind_Exception* exception) {
    for (;;) {
        Registers& r = context.registers;
        if (r.r[kReturn] == 0 || !describe(r.r[kReturn] - 1, context.frame)) return _URC_END_OF_STACK;
        Registers caller = r;
        leave(context.frame, caller);
        if (context.frame.personality) {
            const bool takes_it = caller.r[kRsp] == exception->private_2;
            const int actions = _UA_CLEANUP_PHASE | (takes_it ? _UA_HANDLER_FRAME : 0);
            switch (reinterpret_cast<Personality>(context.frame.personality)(1, actions, exception->exception_class, exception, &context)) {
            case _URC_INSTALL_CONTEXT: go_on_with(&r); __builtin_trap();
            case _URC_CONTINUE_UNWIND: if (!takes_it) break; __builtin_trap();
            default: return _URC_FATAL_PHASE2_ERROR;
            }
        }
        r = caller;
    }
}
}  // namespace

extern "C" {

_Unwind_Reason_Code _Unwind_RaiseException(_Unwind_Exception* exception) {
    _Unwind_Context context;
    capture_registers(&context.registers);
    const Registers start = context.registers;
    exception->private_1 = exception->private_2 = 0;
    for (;;) {                                           // the first pass: who takes it? Nothing has changed if nobody does
        Registers& r = context.registers;
        if (r.r[kReturn] == 0 || !describe(r.r[kReturn] - 1, context.frame)) return _URC_END_OF_STACK;
        Registers caller = r;
        leave(context.frame, caller);
        if (context.frame.personality) {
            const auto answer = reinterpret_cast<Personality>(context.frame.personality)(1, _UA_SEARCH_PHASE, exception->exception_class, exception, &context);
            if (answer == _URC_HANDLER_FOUND) { exception->private_2 = caller.r[kRsp]; break; }
            if (answer != _URC_CONTINUE_UNWIND) return _URC_FATAL_PHASE1_ERROR;
        }
        r = caller;
    }
    context.registers = start;
    return clean_up(context, exception);
}

void _Unwind_Resume(_Unwind_Exception* exception) {
    _Unwind_Context context;
    capture_registers(&context.registers);
    clean_up(context, exception);
    __builtin_trap();
}

u64 _Unwind_GetIPInfo(_Unwind_Context* context, int* before_instruction) { *before_instruction = 0; return context->registers.r[kReturn]; }
u64 _Unwind_GetLanguageSpecificData(_Unwind_Context* context) { return context->frame.data_area; }
u64 _Unwind_GetRegionStart(_Unwind_Context* context) { return context->frame.begin; }
void _Unwind_SetGR(_Unwind_Context* context, int index, u64 value) { context->registers.r[index] = value; }
void _Unwind_SetIP(_Unwind_Context* context, u64 value) {
    context->registers.r[kReturn] = value;
    context->registers.r[kRsp] += context->frame.argument_bytes;                                         // arguments that the call left on the stack
}

}  // extern "C"
