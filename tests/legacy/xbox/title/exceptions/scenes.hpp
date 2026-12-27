// Functions for what only the kernel of the console can answer. The others are those of the family's own test (tests/legacy/x86/exceptions), which has a small kernel of its
// own: here the same functions run under the real one.
#pragma once
#include "legacy/x86/exceptions/handlers.hpp"
#include "legacy/x86/exceptions/scenes_cxx.hpp"
#include "legacy/x86/exceptions/scenes_jump.hpp"
#include "legacy/x86/exceptions/scenes_seh.hpp"

namespace exceptions_title {
using namespace exceptions_test;

// Where the context record of this console has its registers.
enum : int32_t { kContextEcx = 0x218, kContextEip = 0x224 };

struct Title : Guest {
    Title() {
        data.align(4, 0);
        data.label("kernel");
        static constexpr struct { const char* name; uint32_t ordinal; } kImports[] = {{"raise", 302}, {"unwind", 312}, {"status", 303}, {"walk", 319}, {"callers", 288}, {"context", 265},
                                                                                      {"bug_check", 96}, {"leave", 49}};
        for (const auto& i : kImports) {
            data.label(std::string("kernel.") + i.name);
            data.word(0x80000000u | i.ordinal);
        }
        data.word(0);
        variable("case", 1);
        variable("results", 64);
        variable("status.seen", 2);
        variable("trace", 8);
        variable("trace.count", 1);
        variable("callers", 2);
        variable("captured", 0x238 / 4);
    }
    void kernel(const char* name) { call_slot(data.at(std::string("kernel.") + name)); }

    struct Argument {
        uint32_t value = 0;
        const char* function = nullptr;
        Argument(uint32_t v) : value(v) {}
        Argument(int v) : value(uint32_t(v)) {}
        Argument(const char* f) : function(f) {}
    };
    // Calls a function and keeps what it returns.
    uint32_t results = 0;
    void run(const std::string& name, std::initializer_list<Argument> arguments) {
        for (const Argument* a = arguments.end(); a != arguments.begin();) {
            --a;
            if (a->function) push_label(a->function); else push(a->value);
        }
        call(name);
        label("main." + name + ".back");
        if (arguments.size()) drop(uint32_t(arguments.size()));
        mov(at_variable("results", 4 * results++), eax);
    }
};

// RaiseException(code, flags, count, parameters), as a title's run time has it: it makes the record, and the kernel is asked with that.
inline void add_raise_exception(Title& a) {
    a.function("raise_exception");
    a.push(ebp);
    a.mov(ebp, esp);
    a.sub(esp, imm(0x50));
    a.push(esi);
    a.push(edi);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x50), eax);
    a.mov(eax, mem(ebp, 12));
    a.op(ZYDIS_MNEMONIC_AND, {eax, imm(1)});
    a.mov(mem(ebp, -0x4C), eax);
    a.zero(eax);
    a.mov(mem(ebp, -0x48), eax);
    a.mov(mem(ebp, -0x40), eax);
    a.mov(esi, mem(ebp, 20));
    a.test(esi, esi);
    a.jcc(kZero, "raise_exception.go");
    a.mov(ecx, mem(ebp, 16));
    a.mov(mem(ebp, -0x40), ecx);
    a.lea(edi, mem(ebp, -0x3C));
    a.raw({0xF3, 0xA5});                                                        // rep movsd
    a.label("raise_exception.go");
    a.lea(eax, mem(ebp, -0x50));
    a.push(eax);
    a.kernel("raise");
    a.label("raise_exception.back");
    a.pop(edi);
    a.pop(esi);
    a.leave();
    a.ret(16);
}

inline void context_to_ecx(Title& a) {
    a.mov(ecx, mem(ebp, -0x14));
    a.mov(ecx, mem(ecx, 4));
}

inline void add_filters_that_continue(Title& a) {
    // (v): v / 0, and the filter puts 5 into the register with the divisor: v / 5.
    a.scene("repairs");
    a.try_prologue("repairs.table", 0);
    a.level(0);
    a.mov(eax, mem(ebp, 8));
    a.op(ZYDIS_MNEMONIC_CDQ);
    a.zero(ecx);
    a.op(ZYDIS_MNEMONIC_IDIV, {ecx});
    a.level(kNone);
    a.jmp("repairs.end");
    a.label("repairs.filter");
    context_to_ecx(a);
    a.mov(mem(ecx, kContextEcx), imm(5));
    a.mov(eax, imm(kNone));
    a.ret();
    a.except_block("repairs.block");
    a.level(kNone);
    a.mov(eax, imm(0xBAD));
    a.label("repairs.end");
    a.try_epilogue();
    a.scope_table("repairs.table", {{kNone, "repairs.filter", "repairs.block"}});

    // (v): the filter goes on behind the divide: v.
    a.scene("skips");
    a.try_prologue("skips.table", 0);
    a.level(0);
    a.mov(eax, mem(ebp, 8));
    a.op(ZYDIS_MNEMONIC_CDQ);
    a.zero(ecx);
    a.op(ZYDIS_MNEMONIC_IDIV, {ecx});
    a.level(kNone);
    a.jmp("skips.end");
    a.label("skips.filter");
    context_to_ecx(a);
    a.add(mem(ecx, kContextEip), imm(2));
    a.mov(eax, imm(kNone));
    a.ret();
    a.except_block("skips.block");
    a.level(kNone);
    a.mov(eax, imm(0xBAD));
    a.label("skips.end");
    a.try_epilogue();
    a.scope_table("skips.table", {{kNone, "skips.filter", "skips.block"}});

    // (v): a breakpoint that a debugger would have answered: v + 1.
    a.scene("breaks");
    a.try_prologue("breaks.table", 0);
    a.level(0);
    a.mov(eax, mem(ebp, 8));
    a.test(eax, eax);
    a.jcc(kZero, "breaks.on");
    a.raw({0xCC});
    a.label("breaks.on");
    a.inc(eax);
    a.level(kNone);
    a.jmp("breaks.end");
    a.label("breaks.filter");
    context_to_ecx(a);
    a.inc(mem(ecx, kContextEip));
    a.mov(eax, imm(kNone));
    a.ret();
    a.except_block("breaks.block");
    a.level(kNone);
    a.mov(eax, imm(0xBAD));
    a.label("breaks.end");
    a.try_epilogue();
    a.scope_table("breaks.table", {{kNone, "breaks.filter", "breaks.block"}});
}

inline void add_questions(Title& a) {
    // A status that the title raises: its code and its flags, which say that it cannot be continued, added up.
    a.scene("status");
    a.try_prologue("status.table", 0);
    a.level(0);
    a.push(0xC000009Au);
    a.kernel("status");
    a.level(kNone);
    a.mov(eax, imm(0xBAD));
    a.jmp("status.end");
    a.label("status.filter");
    a.mov(ecx, mem(ebp, -0x14));
    a.mov(ecx, mem(ecx));
    a.mov(eax, mem(ecx));
    a.mov(a.at_variable("status.seen"), eax);
    a.mov(eax, mem(ecx, 4));
    a.mov(a.at_variable("status.seen", 4), eax);
    a.mov(eax, imm(1));
    a.ret();
    a.except_block("status.block");
    a.level(kNone);
    a.mov(eax, a.at_variable("status.seen"));
    a.add(eax, a.at_variable("status.seen", 4));
    a.label("status.end");
    a.try_epilogue();
    a.scope_table("status.table", {{kNone, "status.filter", "status.block"}});

    // Who called: how many functions, and their addresses in `trace`, `callers` and `captured`.
    a.scene("looks");
    a.push(ebp);
    a.mov(ebp, esp);
    a.call("looks.inner");
    a.label("looks.outer.back");
    a.mov(eax, a.at_variable("trace.count"));
    a.pop(ebp);
    a.ret();
    a.function("looks.inner");
    a.push(ebp);
    a.mov(ebp, esp);
    a.push(uint32_t(0));
    a.push(uint32_t(8));
    a.push(a.data.at("trace"));
    a.kernel("walk");
    a.label("looks.inner.back");
    a.mov(a.at_variable("trace.count"), eax);
    a.push(a.data.at("callers") + 4);
    a.push(a.data.at("callers"));
    a.kernel("callers");
    a.push(a.data.at("captured"));
    a.kernel("context");
    a.pop(ebp);
    a.ret();
}

}  // namespace exceptions_title
