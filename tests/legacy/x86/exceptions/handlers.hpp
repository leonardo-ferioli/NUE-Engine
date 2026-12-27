// What a C run time brings for exceptions, written for this test: only the interface is the known one. A handler is called with (record, frame, context, dispatcher), cdecl,
// once to be asked, and once more with flag 2 or 4 in the record when its frame is to be taken away.
#pragma once
#include "guest.hpp"

namespace exceptions_test {

// For frames with a scope table.
inline void add_block_handler(Guest& a) {
    a.function("block_handler");
    a.push(ebp);
    a.mov(ebp, esp);
    a.sub(esp, imm(8));
    a.push_registers();
    a.mov(ebx, mem(ebp, 0x0C));                                                 // the frame
    a.mov(eax, mem(ebp, 8));
    a.test(mem(eax, 4), imm(6));
    a.jcc(kNotZero, "block_handler.unwinding");
    a.mov(mem(ebp, -8), eax);                                                   // the filter finds record and context through [its ebp - 14h]
    a.mov(ecx, mem(ebp, 0x10));
    a.mov(mem(ebp, -4), ecx);
    a.lea(eax, mem(ebp, -8));
    a.mov(mem(ebx, -4), eax);
    a.mov(esi, mem(ebx, 0x0C));
    a.label("block_handler.level");
    a.cmp(esi, imm(kNone));
    a.jcc(kZero, "block_handler.declined");
    a.lea(edi, mem_index(esi, esi, 2));
    a.mov(ecx, mem(ebx, 8));
    a.lea(edi, mem_index(ecx, edi, 4));
    a.mov(eax, mem(edi, 4));
    a.test(eax, eax);
    a.jcc(kZero, "block_handler.outer");
    a.push(ebp);
    a.push_registers();
    a.lea(ebp, mem(ebx, 0x10));
    a.call_through(eax);
    a.pop_registers();
    a.pop(ebp);
    a.test(eax, eax);
    a.jcc(kSign, "block_handler.goes_on");
    a.jcc(kNotZero, "block_handler.taken");
    a.label("block_handler.outer");
    a.mov(esi, mem(edi));
    a.jmp("block_handler.level");
    a.label("block_handler.taken");
    a.push_registers();                                                         // unwind keeps only ebp
    a.push(uint32_t(0));
    a.push(mem(ebp, 8));
    a.push(uint32_t(0));
    a.push(ebx);
    a.import("unwind");
    a.pop_registers();
    a.push(esi);
    a.push(ebx);
    a.call("leave_levels");
    a.drop(2);
    a.mov(eax, mem(edi));
    a.mov(mem(ebx, 0x0C), eax);                                                 // the block stands outside of its __try
    a.lea(ebp, mem(ebx, 0x10));
    a.call_through(mem(edi, 8));                                                // and does not come back
    a.label("block_handler.unwinding");
    a.push(kNone);
    a.push(ebx);
    a.call("leave_levels");
    a.drop(2);
    a.label("block_handler.declined");
    a.mov(eax, imm(1));
    a.jmp("block_handler.end");
    a.label("block_handler.goes_on");
    a.zero(eax);
    a.label("block_handler.end");
    a.pop_registers();
    a.mov(esp, ebp);
    a.pop(ebp);
    a.ret();

    a.function("leave_levels");                                                 // (frame, level): the __finally blocks from the present level out to that one
    a.push(ebp);
    a.push_registers();
    a.mov(ebx, mem(esp, 0x14));
    a.label("leave_levels.next");
    a.mov(esi, mem(ebx, 0x0C));
    a.cmp(esi, imm(kNone));
    a.jcc(kZero, "leave_levels.end");
    a.cmp(esi, mem(esp, 0x18));
    a.jcc(kZero, "leave_levels.end");
    a.lea(edi, mem_index(esi, esi, 2));
    a.mov(ecx, mem(ebx, 8));
    a.lea(edi, mem_index(ecx, edi, 4));
    a.mov(eax, mem(edi));
    a.mov(mem(ebx, 0x0C), eax);
    a.cmp(mem(edi, 4), imm(0));
    a.jcc(kNotZero, "leave_levels.next");
    a.push(ebx);
    a.lea(ebp, mem(ebx, 0x10));
    a.call_through(mem(edi, 8));
    a.pop(ebx);
    a.jmp("leave_levels.next");
    a.label("leave_levels.end");
    a.pop_registers();
    a.pop(ebp);
    a.ret();

    // The frame of try_prologue_by_helper, for its caller: called after push size, push table.
    a.function("try_prologue");
    a.push_label("block_handler");
    a.chain_to_eax();
    a.push(eax);
    a.mov(eax, mem(esp, 0x10));                                                 // how much
    a.mov(mem(esp, 0x10), ebp);
    a.lea(ebp, mem(esp, 0x10));
    a.sub(esp, eax);
    a.push_registers();
    a.mov(mem(ebp, -0x18), esp);
    a.mov(ecx, mem(ebp, -8));                                                   // where to return to, and the table in its place
    a.mov(eax, mem(ebp, -4));
    a.mov(mem(ebp, -8), eax);
    a.mov(mem(ebp, -4), imm(kNone));
    a.lea(eax, mem(ebp, -0x10));
    a.eax_to_chain();
    a.push(ecx);
    a.ret();
    a.function("try_epilogue");
    a.mov(ecx, mem(ebp, -0x10));
    a.ecx_to_chain();
    a.pop(ecx);
    a.pop_registers();
    a.leave();
    a.push(ecx);
    a.ret();
}

// For frames with states; eax has the table. Every catch block here takes everything, and gets the first word of the object.
inline void add_state_handler(Guest& a) {
    a.function("state_handler");
    a.push(ebp);
    a.mov(ebp, esp);
    a.push_registers();
    a.mov(edi, eax);
    a.mov(ebx, mem(ebp, 0x0C));
    a.mov(eax, mem(ebp, 8));
    a.test(mem(eax, 4), imm(6));
    a.jcc(kNotZero, "state_handler.unwinding");
    a.mov(ecx, mem(ebx, 8));                                                    // the state
    a.mov(edx, mem(edi, 0x0C));
    a.mov(esi, mem(edi, 0x10));                                                 // the tries, the inner ones first
    a.label("state_handler.try");
    a.test(edx, edx);
    a.jcc(kZero, "state_handler.declined");
    a.cmp(ecx, mem(esi));
    a.jcc(kLess, "state_handler.next");
    a.cmp(ecx, mem(esi, 4));
    a.jcc(kLessOrEqual, "state_handler.taken");
    a.label("state_handler.next");
    a.add(esi, imm(20));
    a.dec(edx);
    a.jmp("state_handler.try");
    a.label("state_handler.taken");
    a.mov(eax, mem(esi, 0x10));
    a.mov(ecx, mem(eax, 8));
    a.test(ecx, ecx);
    a.jcc(kZero, "state_handler.unwind");
    a.mov(edx, mem(ebp, 8));
    a.mov(edx, mem(edx, 0x18));                                                 // the second parameter of the exception: the object
    a.mov(edx, mem(edx));
    a.mov(mem_index(ebx, ecx, 1, 0x0C), edx);
    a.label("state_handler.unwind");
    a.push_registers();
    a.push(uint32_t(0));
    a.push(mem(ebp, 8));
    a.push(uint32_t(0));
    a.push(ebx);
    a.import("unwind");
    a.pop_registers();
    a.push(mem(esi));
    a.push(edi);
    a.push(ebx);
    a.call("leave_states");
    a.drop(3);
    a.mov(eax, mem(esi, 4));
    a.inc(eax);
    a.mov(mem(ebx, 8), eax);                                                    // the state of the catch block
    a.mov(eax, mem(esi, 0x10));
    a.mov(eax, mem(eax, 0x0C));
    a.push(ebx);
    a.push(mem(ebx, -4));                                                       // the block may put its own stack pointer there, for a try inside it
    a.lea(ebp, mem(ebx, 0x0C));
    a.call_through(eax);
    a.pop(ecx);
    a.pop(ebx);
    a.mov(mem(ebx, -4), ecx);
    a.mov(esp, ecx);
    a.lea(ebp, mem(ebx, 0x0C));
    a.raw({0xFF, 0xE0});                                                        // jmp eax: where the function goes on
    a.label("state_handler.unwinding");
    a.push(kNone);
    a.push(edi);
    a.push(ebx);
    a.call("leave_states");
    a.drop(3);
    a.label("state_handler.declined");
    a.mov(eax, imm(1));
    a.pop_registers();
    a.pop(ebp);
    a.ret();

    a.function("leave_states");                                                 // (frame, table, state): undoes the states from the present one to that one
    a.push(ebp);
    a.push_registers();
    a.mov(ebx, mem(esp, 0x14));
    a.label("leave_states.next");
    a.mov(esi, mem(ebx, 8));
    a.cmp(esi, mem(esp, 0x1C));
    a.jcc(kZero, "leave_states.end");
    a.mov(edi, mem(esp, 0x18));
    a.mov(edi, mem(edi, 8));
    a.lea(edi, mem_index(edi, esi, 8));
    a.mov(eax, mem(edi));
    a.mov(mem(ebx, 8), eax);
    a.mov(eax, mem(edi, 4));
    a.test(eax, eax);
    a.jcc(kZero, "leave_states.next");
    a.push(ebx);
    a.lea(ebp, mem(ebx, 0x0C));
    a.call_through(eax);
    a.pop(ebx);
    a.jmp("leave_states.next");
    a.label("leave_states.end");
    a.pop_registers();
    a.pop(ebp);
    a.ret();

    // The frame of a catch_prologue with Helper, for its caller: eax is the handler.
    a.function("catch_prologue");
    a.push_minus_one();
    a.push(eax);
    a.chain_to_eax();
    a.push(eax);
    a.esp_to_chain();
    a.mov(eax, mem(esp, 0x0C));
    a.mov(mem(esp, 0x0C), ebp);
    a.lea(ebp, mem(esp, 0x0C));
    a.push(eax);
    a.ret();

    a.function("throw_object");                                                 // (object, what is known of its type), stdcall
    a.push(ebp);
    a.mov(ebp, esp);
    a.sub(esp, imm(12));
    a.mov(mem(ebp, -12), imm(0x19930520));
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -8), eax);
    a.mov(eax, mem(ebp, 12));
    a.mov(mem(ebp, -4), eax);
    a.lea(eax, mem(ebp, -12));
    a.push(eax);
    a.push(uint32_t(3));
    a.push(uint32_t(1));
    a.push(0xE06D7363u);
    a.import("raise");
    a.leave();
    a.ret(8);
}

// setjmp and longjmp: a buffer of {ebp, ebx, edi, esi, esp, return address, frame at fs:[0]}.
inline void add_jumps(Guest& a) {
    a.function("save_context");                                                 // (buffer, unused)
    a.mov(edx, mem(esp, 4));
    a.mov(mem(edx), ebp);
    a.mov(mem(edx, 4), ebx);
    a.mov(mem(edx, 8), edi);
    a.mov(mem(edx, 0x0C), esi);
    a.mov(mem(edx, 0x10), esp);
    a.mov(eax, mem(esp));
    a.mov(mem(edx, 0x14), eax);
    a.chain_to_eax();
    a.mov(mem(edx, 0x18), eax);
    a.zero(eax);
    a.ret();

    a.scene("leap");                                                            // (buffer, value)
    a.push(ebp);
    a.mov(ebp, esp);
    a.mov(eax, mem(ebp, 8));
    a.mov(eax, mem(eax, 0x18));
    a.compare_eax_with_chain();
    a.jcc(kZero, "leap.there");
    a.push(uint32_t(0));
    a.push(uint32_t(0));
    a.push(uint32_t(0));
    a.push(eax);
    a.import("unwind");
    a.label("leap.there");
    a.mov(edx, mem(ebp, 8));
    a.mov(eax, mem(ebp, 12));
    a.test(eax, eax);
    a.jcc(kNotZero, "leap.value");
    a.inc(eax);
    a.label("leap.value");
    a.mov(ebx, mem(edx, 4));
    a.mov(edi, mem(edx, 8));
    a.mov(esi, mem(edx, 0x0C));
    a.mov(ebp, mem(edx));
    a.mov(esp, mem(edx, 0x10));
    a.add(esp, imm(4));
    a.op(ZYDIS_MNEMONIC_JMP, {mem(edx, 0x14)});
}

}  // namespace exceptions_test
