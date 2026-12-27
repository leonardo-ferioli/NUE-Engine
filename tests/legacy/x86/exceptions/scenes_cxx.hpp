// Functions with try, catch and objects to destroy.
#pragma once
#include "guest.hpp"

namespace exceptions_test {

// What `throw` says of a type: `name`.thrown. destroy and copy may be null.
inline void add_type(Guest& a, const std::string& name, const char* decorated, const char* destroy, const char* copy) {
    Asm& d = a.data;
    d.align(4, 0);
    d.label(name + ".type");
    d.address("import.raise");                                                  // the vtable of type_info: any address
    d.word(0);
    d.text(decorated);
    d.align(4, 0);
    d.label(name + ".thrown");
    d.word(0);
    if (destroy) d.address(destroy); else d.word(0);
    d.word(0);
    d.address(name + ".types");
    d.label(name + ".types");
    d.word(1);
    d.address(name + ".catchable");
    d.label(name + ".catchable");
    d.word(1);
    d.address(name + ".type");
    d.word(0);
    d.word(kNone);
    d.word(0);
    d.word(4);
    if (copy) d.address(copy); else d.word(0);
}

// (v): throws v, or comes back when it is 0.
inline void add_thrower(Guest& a, const std::string& name, const std::string& type) {
    a.scene(name);
    a.push(ebp);
    a.mov(ebp, esp);
    a.push(ecx);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -4), eax);
    a.test(eax, eax);
    a.jcc(kZero, name + ".end");
    a.push_label(type + ".thrown");
    a.lea(eax, mem(ebp, -4));
    a.push(eax);
    a.call("throw_object");
    a.label(name + ".end");
    a.mov(esp, ebp);
    a.pop(ebp);
    a.ret();
}

inline void add_throwers(Guest& a) {
    add_type(a, "int", ".H", nullptr, nullptr);
    add_type(a, "thing", ".?AVthing@@", "thing.destroy", "thing.copy");
    add_thrower(a, "throws", "int");
    add_thrower(a, "throws_thing", "thing");
    a.function("thing.destroy");                                                // only the table of the throw names these two
    a.mov(eax, imm(0xD0));
    a.ret();
    a.function("thing.copy");
    a.mov(eax, imm(0xC0));
    a.ret();
}

inline void throw_value(Guest& a, const Operand& v) {
    a.push(v);
    a.call("throws");
    a.drop(1);
}

inline void add_cxx_scenes(Guest& a) {
    add_throwers(a);

    // (v): v + 1000, with an object to destroy inside the try. It throws 2 * v; the catch block adds what it caught.
    a.scene("catches");
    a.catch_prologue("catches.handler", 2);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x14), eax);
    a.level(0);
    a.level(1);
    a.add(eax, eax);
    throw_value(a, eax);
    a.level(0);
    a.call("catches.undo");
    a.level(kNone);
    a.jmp("catches.on");
    a.label("catches.block");
    a.mov(eax, mem(ebp, -0x18));
    a.add(mem(ebp, -0x14), eax);
    a.go_on_at("catches.on");
    a.label("catches.on");
    a.level(kNone);
    a.mov(eax, mem(ebp, -0x14));
    a.add(eax, imm(1000));
    a.catch_epilogue();
    a.label("catches.undo");
    a.note(1);
    a.ret();
    a.states("catches.handler", {{kNone, nullptr}, {0, "catches.undo"}, {kNone, nullptr}}, {{0, 1, 2, -0x18, "catches.block"}});

    // (v): throws v, then v + 1 from where the first catch block went on, then the sum of what it caught out of the function.
    a.scene("again");
    a.catch_prologue("again.handler", 2, Guest::ChainFirst);
    a.mov(mem(ebp, -0x14), imm(0));
    a.level(0);
    throw_value(a, mem(ebp, 8));
    a.level(kNone);
    a.jmp("again.second");
    a.label("again.block1");
    a.mov(eax, mem(ebp, -0x18));
    a.add(mem(ebp, -0x14), eax);
    a.go_on_at("again.second");
    a.label("again.second");
    a.level(2);
    a.mov(eax, mem(ebp, 8));
    a.inc(eax);
    throw_value(a, eax);
    a.level(kNone);
    a.jmp("again.third");
    a.label("again.block2");
    a.mov(eax, mem(ebp, -0x18));
    a.add(mem(ebp, -0x14), eax);
    a.go_on_at("again.third");
    a.label("again.third");
    a.level(kNone);
    throw_value(a, mem(ebp, -0x14));
    a.mov(eax, mem(ebp, -0x14));
    a.catch_epilogue();
    a.states("again.handler", {{kNone, nullptr}, {kNone, nullptr}, {kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 1, -0x18, "again.block1"}, {2, 2, 3, -0x18, "again.block2"}});

    // (v): the catch block throws v + 100 itself, out of the function.
    a.scene("rethrows");
    a.catch_prologue("rethrows.handler", 1);
    a.level(0);
    throw_value(a, mem(ebp, 8));
    a.level(kNone);
    a.jmp("rethrows.on");
    a.label("rethrows.block");
    a.note(1);
    a.mov(eax, mem(ebp, -0x14));
    a.add(eax, imm(100));
    throw_value(a, eax);
    a.go_on_at("rethrows.on");
    a.label("rethrows.on");
    a.level(kNone);
    a.mov(eax, imm(0xBAD));
    a.catch_epilogue();
    a.states("rethrows.handler", {{kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 1, -0x14, "rethrows.block"}});

    // (function, v): what it returns, or 5000 more than what it throws.
    a.scene("outside");
    a.catch_prologue("outside.handler", 1, Guest::Helper);
    a.level(0);
    a.push(mem(ebp, 12));
    a.call_through(mem(ebp, 8));
    a.drop(1);
    a.level(kNone);
    a.jmp("outside.end");
    a.label("outside.block");
    a.go_on_at("outside.on");
    a.label("outside.on");
    a.level(kNone);
    a.mov(eax, mem(ebp, -0x14));
    a.add(eax, imm(5000));
    a.label("outside.end");
    a.catch_epilogue();
    a.states("outside.handler", {{kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 1, -0x14, "outside.block"}});

    // (n): a try in a loop whose catch block goes on with the next round; n times 1.
    a.scene("rounds");
    a.catch_prologue("rounds.handler", 3);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x14), eax);
    a.mov(mem(ebp, -0x1C), imm(0));
    a.label("rounds.again");
    a.level(0);
    a.push(uint32_t(1));
    a.call("throws");
    a.drop(1);
    a.level(kNone);
    a.jmp("rounds.end");
    a.label("rounds.block");
    a.mov(eax, mem(ebp, -0x18));
    a.add(mem(ebp, -0x1C), eax);
    a.go_on_at("rounds.next");
    a.label("rounds.next");
    a.level(kNone);
    a.dec(mem(ebp, -0x14));
    a.jcc(kNotZero, "rounds.again");
    a.label("rounds.end");
    a.mov(eax, mem(ebp, -0x1C));
    a.catch_epilogue();
    a.states("rounds.handler", {{kNone, nullptr}, {kNone, nullptr}}, {{0, 0, 1, -0x18, "rounds.block"}});

    // (n): a catch block with a loop, and in the loop a try with a catch block of its own: 5 * n + 3 + 0x1234, the last of them from the block's own stack.
    a.scene("nested");
    a.catch_prologue("nested.handler", 4);
    a.mov(eax, mem(ebp, 8));
    a.mov(mem(ebp, -0x1C), eax);
    a.mov(mem(ebp, -0x20), imm(0));
    a.level(0);
    a.push(uint32_t(3));
    a.call("throws");
    a.drop(1);
    a.level(kNone);
    a.jmp("nested.on");
    a.label("nested.block");
    a.push(uint32_t(0x1234));
    a.mov(mem(ebp, -0x10), esp);
    a.label("nested.again");
    a.level(2);
    a.push(uint32_t(5));
    a.call("throws");
    a.drop(1);
    a.level(1);
    a.jmp("nested.inner_on");
    a.label("nested.inner");
    a.mov(eax, mem(ebp, -0x18));
    a.add(mem(ebp, -0x20), eax);
    a.go_on_at("nested.inner_on");
    a.label("nested.inner_on");
    a.level(1);
    a.dec(mem(ebp, -0x1C));
    a.jcc(kNotZero, "nested.again");
    a.pop(ecx);
    a.add(mem(ebp, -0x20), ecx);
    a.go_on_at("nested.on");
    a.label("nested.on");
    a.level(kNone);
    a.mov(eax, mem(ebp, -0x20));
    a.add(eax, mem(ebp, -0x14));
    a.catch_epilogue();
    a.states("nested.handler", {{kNone, nullptr}, {kNone, nullptr}, {1, nullptr}, {1, nullptr}}, {{2, 2, 3, -0x18, "nested.inner"}, {0, 0, 3, -0x14, "nested.block"}});
}

}  // namespace exceptions_test
