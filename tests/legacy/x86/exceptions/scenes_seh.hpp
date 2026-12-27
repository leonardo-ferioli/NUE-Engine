// Functions with __try.
#pragma once
#include "guest.hpp"

namespace exceptions_test {

// Three calls deep, with registers of its own at each and without a frame pointer in the middle: raises the code. It comes back when a filter says to go on.
inline void add_raisers(Guest& a) {
    a.scene("deep1");
    a.push(ebp);
    a.mov(ebp, esp);
    a.push_registers();
    a.mov(ebx, imm(0x5555));
    a.mov(esi, imm(0x6666));
    a.mov(edi, imm(0x7777));
    a.push(mem(ebp, 8));
    a.call("deep2");
    a.drop(1);
    a.pop_registers();
    a.pop(ebp);
    a.ret();
    a.function("deep2");
    a.sub(esp, imm(0x20));
    a.push(mem(esp, 0x24));
    a.call("deep3");
    a.add(esp, imm(0x24));
    a.ret();
    a.function("deep3");
    a.push(uint32_t(0));
    a.push(uint32_t(0));
    a.push(uint32_t(0));
    a.push(mem(esp, 0x10));
    a.import("raise");
    a.mov(eax, imm(0x33));
    a.ret();
}

inline void raise_deep(Guest& a, uint32_t code) {
    a.push(code);
    a.call("deep1");
    a.drop(1);
}

inline void add_seh_scenes(Guest& a) {
    // (v, code): v + 100 when the filter takes the code, 7 when it says to go on, and the exception goes past it otherwise.
    a.scene("except");
    a.try_prologue("except.table", 1);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x1C), eax);
    a.mov(ebx, imm(0x111));
    a.mov(esi, imm(0x222));
    a.mov(edi, imm(0x333));
    a.level(0);
    a.push(mem(ebp, 12));
    a.call("deep1");
    a.drop(1);
    a.level(kNone);
    a.mov(eax, imm(7));
    a.jmp("except.end");
    a.label("except.filter");
    a.mov(eax, mem(ebp, -0x14));
    a.mov(eax, mem(eax));
    a.mov(eax, mem(eax));
    a.cmp(eax, imm(kGoOn));
    a.jcc(kZero, "except.go_on");
    a.zero(ecx);
    a.cmp(eax, imm(kTaken));
    a.raw({0x0F, 0x94, 0xC1});                                                  // sete cl
    a.mov(eax, ecx);
    a.ret();
    a.filter("except.go_on", kNone);
    a.except_block("except.block");
    a.level(kNone);
    a.mov(eax, mem(ebp, -0x1C));
    a.add(eax, imm(100));
    a.label("except.end");
    a.try_epilogue();
    a.scope_table("except.table", {{kNone, "except.filter", "except.block"}});

    // Two __finally blocks here and one in the function it calls. (code): 0 raises nothing.
    a.function("guarded");
    a.try_prologue("guarded.table", 0);
    a.level(0);
    a.cmp(mem(ebp, 8), imm(0));
    a.jcc(kZero, "guarded.quiet");
    a.push(mem(ebp, 8));
    a.call("deep1");
    a.drop(1);
    a.label("guarded.quiet");
    a.level(kNone);
    a.call("guarded.finally");
    a.jmp("guarded.end");
    a.label("guarded.finally");
    a.note(3);
    a.ret();
    a.label("guarded.end");
    a.zero(eax);
    a.try_epilogue();
    a.scope_table("guarded.table", {{kNone, nullptr, "guarded.finally"}});

    a.scene("order");
    a.try_prologue_by_helper("order.table", 1);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x1C), eax);
    a.level(0);
    a.level(1);
    a.level(2);
    a.push(mem(ebp, 8));
    a.call("guarded");
    a.drop(1);
    a.level(1);
    a.call("order.inner");
    a.level(0);
    a.call("order.outer");
    a.level(kNone);
    a.zero(eax);
    a.jmp("order.end");
    a.label("order.inner");
    a.note(2);
    a.ret();
    a.label("order.outer");
    a.note(1);
    a.ret();
    a.label("order.filter");
    a.note(5);
    a.mov(eax, imm(1));
    a.ret();
    a.except_block("order.block");
    a.level(kNone);
    a.note(9);
    a.mov(eax, mem(ebp, -0x1C));
    a.label("order.end");
    a.call("try_epilogue");
    a.ret();
    a.scope_table("order.table", {{kNone, "order.filter", "order.block"}, {0, nullptr, "order.outer"}, {1, nullptr, "order.inner"}});

    // (n): the block goes back into the __try, n times; how often it ran.
    a.scene("retry");
    a.try_prologue("retry.table", 2);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x1C), eax);
    a.mov(mem(ebp, -0x20), imm(0));
    a.label("retry.again");
    a.level(0);
    raise_deep(a, kAny);
    a.level(kNone);
    a.jmp("retry.end");
    a.filter("retry.filter", 1);
    a.except_block("retry.block");
    a.level(kNone);
    a.inc(mem(ebp, -0x20));
    a.dec(mem(ebp, -0x1C));
    a.jcc(kNotZero, "retry.again");
    a.label("retry.end");
    a.mov(eax, mem(ebp, -0x20));
    a.try_epilogue();
    a.scope_table("retry.table", {{kNone, "retry.filter", "retry.block"}});

    // (depth, who): calls itself down to 0, where it raises; the activation with depth `who` takes it: who + 10, and 1000 more for each one above.
    a.scene("recursive");
    a.try_prologue("recursive.table", 0);
    a.level(0);
    a.mov(eax, mem(ebp, 8));
    a.test(eax, eax);
    a.jcc(kZero, "recursive.raise");
    a.push(mem(ebp, 12));
    a.dec(eax);
    a.push(eax);
    a.call("recursive");
    a.drop(2);
    a.add(eax, imm(1000));
    a.jmp("recursive.done");
    a.label("recursive.raise");
    raise_deep(a, kAny);
    a.mov(eax, imm(7777));
    a.label("recursive.done");
    a.level(kNone);
    a.jmp("recursive.end");
    a.label("recursive.filter");
    a.mov(ecx, a.at_variable("log.count"));
    a.mov(eax, mem(ebp, 8));
    a.mov(table(a.data.at("log"), ecx), eax);
    a.inc(a.at_variable("log.count"));
    a.zero(ecx);
    a.cmp(eax, mem(ebp, 12));
    a.raw({0x0F, 0x94, 0xC1});
    a.mov(eax, ecx);
    a.ret();
    a.except_block("recursive.block");
    a.level(kNone);
    a.mov(eax, mem(ebp, 8));
    a.add(eax, imm(10));
    a.label("recursive.end");
    a.try_epilogue();
    a.scope_table("recursive.table", {{kNone, "recursive.filter", "recursive.block"}});

    // A __try inside a __finally block that runs during an unwind. While it is there the block's own stack pointer stands in the frame.
    a.scene("inside");
    a.try_prologue("inside.table", 0);
    a.level(0);
    a.level(1);
    raise_deep(a, kAny);
    a.level(0);
    a.call("inside.finally");
    a.level(kNone);
    a.zero(eax);
    a.jmp("inside.end");
    a.filter("inside.filter", 1);
    a.label("inside.finally");
    a.push(mem(ebp, -0x18));
    a.mov(mem(ebp, -0x18), esp);
    a.level(2);
    raise_deep(a, kTaken);
    a.level(0);
    a.jmp("inside.finally.end");
    a.label("inside.inner_filter");
    a.note(6);
    a.mov(eax, imm(1));
    a.ret();
    a.except_block("inside.inner_block");
    a.level(0);
    a.note(2);
    a.label("inside.finally.end");
    a.pop(mem(ebp, -0x18));
    a.note(3);
    a.ret();
    a.except_block("inside.block");
    a.level(kNone);
    a.note(9);
    a.mov(eax, imm(0x42));
    a.label("inside.end");
    a.try_epilogue();
    a.scope_table("inside.table", {{kNone, "inside.filter", "inside.block"}, {0, nullptr, "inside.finally"}, {0, "inside.inner_filter", "inside.inner_block"}});

    // (a, b): a / b, or -1 when the processor cannot. What the filter saw goes to `fault`.
    a.scene("divide");
    a.try_prologue("divide.table", 0);
    a.level(0);
    a.mov(eax, mem(ebp, 8));
    a.op(ZYDIS_MNEMONIC_CDQ);
    a.label("divide.at");
    a.op(ZYDIS_MNEMONIC_IDIV, {mem(ebp, 12)});
    a.level(kNone);
    a.jmp("divide.end");
    a.label("divide.filter");
    a.mov(ecx, mem(ebp, -0x14));
    a.mov(ecx, mem(ecx));
    a.mov(eax, mem(ecx));
    a.mov(a.at_variable("fault"), eax);
    a.mov(edx, mem(ecx, 0x0C));
    a.mov(a.at_variable("fault", 4), edx);
    a.zero(ecx);
    a.cmp(eax, imm(0xC0000094));
    a.raw({0x0F, 0x94, 0xC1});
    a.mov(eax, ecx);
    a.ret();
    a.except_block("divide.block");
    a.level(kNone);
    a.mov(eax, imm(kNone));
    a.label("divide.end");
    a.try_epilogue();
    a.scope_table("divide.table", {{kNone, "divide.filter", "divide.block"}});

    // (function): through a function of the host, which calls it back and holds something meanwhile.
    a.scene("abandon");
    a.try_prologue("abandon.table", 0);
    a.level(0);
    a.push(mem(ebp, 8));
    a.import("host");
    a.level(kNone);
    a.jmp("abandon.end");
    a.filter("abandon.filter", 1);
    a.except_block("abandon.block");
    a.level(kNone);
    a.mov(eax, imm(0x77));
    a.label("abandon.end");
    a.try_epilogue();
    a.scope_table("abandon.table", {{kNone, "abandon.filter", "abandon.block"}});
    a.scene("raises");
    raise_deep(a, kAny);
    a.mov(eax, imm(0x55));
    a.ret();
    a.scene("answers");
    a.mov(eax, imm(0x21));
    a.ret();
}

}  // namespace exceptions_test
