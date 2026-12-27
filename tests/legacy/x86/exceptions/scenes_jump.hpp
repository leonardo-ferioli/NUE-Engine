// Functions that call setjmp (save_context) and longjmp (leap).
#pragma once
#include "guest.hpp"
#include "scenes_seh.hpp"

namespace exceptions_test {

inline void save(Guest& a, const char* buffer) {
    a.push(uint32_t(0));
    a.push_label(buffer);
    a.call("save_context");
}

inline void add_jump_scenes(Guest& a) {
    // (v): longjmp from a function that takes fewer arguments than setjmp and has a __try of its own; no frame pointer here. ebx + v, with ebx as it was at the setjmp.
    a.scene("jump_back");
    a.push(ebx);
    a.push(esi);
    a.mov(ebx, imm(0x0B0B));
    a.mov(esi, imm(0x0E0E));
    save(a, "buffers");
    a.label("jump_back.back");
    a.drop(2);
    a.test(eax, eax);
    a.jcc(kNotZero, "jump_back.second");
    a.push(mem(esp, 0x0C));
    a.call("deeper");
    a.drop(1);
    a.mov(eax, imm(0xBAD));
    a.jmp("jump_back.end");
    a.label("jump_back.second");
    a.add(eax, ebx);
    a.label("jump_back.end");
    a.pop(esi);
    a.pop(ebx);
    a.ret();

    a.function("deeper");
    a.try_prologue("deeper.table", 0);
    a.level(0);
    a.level(1);
    a.push(mem(ebp, 8));
    a.push_label("buffers");
    a.call("leap");
    a.drop(2);
    a.level(0);
    a.call("deeper.finally");
    a.level(kNone);
    a.jmp("deeper.end");
    a.filter("deeper.filter", 1);
    a.label("deeper.finally");
    a.note(7);
    a.ret();
    a.except_block("deeper.block");
    a.level(kNone);
    a.note(8);
    a.label("deeper.end");
    a.zero(eax);
    a.try_epilogue();
    a.scope_table("deeper.table", {{kNone, "deeper.filter", "deeper.block"}, {0, nullptr, "deeper.finally"}});

    a.function("leaps");                                                        // (v)
    a.push(ebp);
    a.mov(ebp, esp);
    a.sub(esp, imm(0x10));
    a.import("mark");
    a.push(mem(ebp, 8));
    a.push_label("buffers");
    a.call("leap");
    a.drop(2);
    a.mov(esp, ebp);
    a.pop(ebp);
    a.ret();

    // (n): setjmp once, and n times back to it.
    a.scene("jump_once");
    a.push(ebp);
    a.mov(ebp, esp);
    a.push(ecx);
    a.mov(mem(ebp, -4), imm(0));
    save(a, "buffers");
    a.label("jump_once.back");
    a.drop(2);
    a.add(mem(ebp, -4), eax);
    a.mov(eax, mem(ebp, -4));
    a.cmp(eax, mem(ebp, 8));
    a.jcc(kNotBelow, "jump_once.end");
    a.push(uint32_t(1));
    a.call("leaps");
    a.drop(1);
    a.mov(eax, imm(0xBAD));
    a.label("jump_once.end");
    a.mov(esp, ebp);
    a.pop(ebp);
    a.ret();

    // (n): for (; n; --n) if (int v = setjmp(b)) total += v; else longjmp(b, 5): the loop that some titles live in.
    a.scene("jump_loop");
    a.push(ebp);
    a.mov(ebp, esp);
    a.push(ecx);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -4), eax);
    a.mov(a.at_variable("total"), imm(0));
    a.label("jump_loop.again");
    save(a, "buffers");
    a.label("jump_loop.back");
    a.drop(2);
    a.test(eax, eax);
    a.jcc(kNotZero, "jump_loop.came");
    a.push(uint32_t(5));
    a.call("leaps");
    a.drop(1);
    a.label("jump_loop.came");
    a.add(a.at_variable("total"), eax);
    a.dec(mem(ebp, -4));
    a.jcc(kNotZero, "jump_loop.again");
    a.mov(eax, a.at_variable("total"));
    a.mov(esp, ebp);
    a.pop(ebp);
    a.ret();

    // (depth, to): each activation has a buffer; the deepest one goes to that of `to`: 77 + 256 * to, and 1000 more for each one above.
    a.scene("jump_far");
    a.push(ebp);
    a.mov(ebp, esp);
    a.push(ebx);
    a.mov(ebx, mem(ebp, 8));
    a.mov(eax, ebx);
    a.op(ZYDIS_MNEMONIC_SHL, {eax, imm(6)});
    a.add(eax, imm(a.data.at("buffers")));
    a.push(uint32_t(0));
    a.push(eax);
    a.call("save_context");
    a.label("jump_far.back");
    a.drop(2);
    a.test(eax, eax);
    a.jcc(kNotZero, "jump_far.came");
    a.test(ebx, ebx);
    a.jcc(kZero, "jump_far.go");
    a.push(mem(ebp, 12));
    a.lea(eax, mem(ebx, -1));
    a.push(eax);
    a.call("jump_far");
    a.drop(2);
    a.add(eax, imm(1000));
    a.jmp("jump_far.end");
    a.label("jump_far.go");
    a.mov(eax, mem(ebp, 12));
    a.op(ZYDIS_MNEMONIC_SHL, {eax, imm(6)});
    a.add(eax, imm(a.data.at("buffers")));
    a.push(uint32_t(77));
    a.push(eax);
    a.call("leap");
    a.drop(2);
    a.label("jump_far.came");
    a.op(ZYDIS_MNEMONIC_SHL, {ebx, imm(8)});
    a.add(eax, ebx);
    a.label("jump_far.end");
    a.pop(ebx);
    a.pop(ebp);
    a.ret();

    // (n): a __try in a loop, whose block calls setjmp and comes back to it: 3 for each round.
    a.scene("mixed");
    a.try_prologue("mixed.table", 2);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x1C), eax);
    a.mov(mem(ebp, -0x20), imm(0));
    a.label("mixed.again");
    a.level(0);
    raise_deep(a, kAny);
    a.level(kNone);
    a.jmp("mixed.end");
    a.filter("mixed.filter", 1);
    a.except_block("mixed.block");
    a.level(kNone);
    save(a, "buffers");
    a.label("mixed.back");
    a.drop(2);
    a.test(eax, eax);
    a.jcc(kNotZero, "mixed.came");
    a.push(uint32_t(3));
    a.call("leaps");
    a.drop(1);
    a.label("mixed.came");
    a.add(mem(ebp, -0x20), eax);
    a.dec(mem(ebp, -0x1C));
    a.jcc(kNotZero, "mixed.again");
    a.label("mixed.end");
    a.mov(eax, mem(ebp, -0x20));
    a.try_epilogue();
    a.scope_table("mixed.table", {{kNone, "mixed.filter", "mixed.block"}});

    a.scene("saves");                                                           // and returns: nobody may go there any more
    save(a, "buffers");
    a.label("saves.back");
    a.drop(2);
    a.ret();
}

}  // namespace exceptions_test
