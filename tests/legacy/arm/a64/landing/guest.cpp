// `visit` goes down by its own recursion, each activation with a landing pad, as a C++ function with a `catch` has one; and setjmp with longjmp over two levels.
#include "a64/landing/maker.hpp"

using namespace arm_test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    A64Asm a;
    a.place("next", hand_guest::kData);                                     // for each depth the function to call: the test fills it
    a.word(0);
    a.word(0x1000);

    a.label("visit");                                                       // visit(depth, catcher): next[depth](depth ? depth - 1 : 0, catcher) + 1
    a.stp_pre(29, 30, 31, -48);
    a.add(29, 31, 0);
    a.stp(19, 20, 31, 16);
    a.str(21, 31, 32);
    a.mov(19, 0);
    a.mov(20, 1);
    a.add(21, 0, 1000);                                                     // another number in each activation, in a register that every callee keeps
    a.adrp(9, "next");
    a.add_page(9, 9, "next");
    a.ldr_index(9, 9, 19);
    a.cbz(0, "visit_go");
    a.sub(0, 0, 1);
    a.label("visit_go");
    a.blr(9);
    a.label("visit_after");
    a.add(0, 0, 1);
    a.label("visit_out");
    a.ldr(21, 31, 32);
    a.ldp(19, 20, 31, 16);
    a.ldp_post(29, 30, 31, 48);
    a.ret();
    a.label("visit_landing");                                               // the exception's number in x0. The sum tells which activation this is, by both registers
    a.add_reg(0, 0, 21);
    a.add_reg(0, 0, 19);
    a.b("visit_out");
    if (a.offset("visit_landing") != 0x50) return std::fprintf(stderr, "visit_landing is at %x: say so in options.toml\n", a.offset("visit_landing")), 1;

    a.label("outer");                                                       // outer(buffers, x): what inner brings back, + x
    a.stp_pre(29, 30, 31, -48);
    a.add(29, 31, 0);
    a.stp(19, 20, 31, 16);
    a.mov(19, 0);
    a.mov(20, 1);
    a.bl("save");
    a.cbnz(0, "outer_back");
    a.mov(0, 19);
    a.mov(1, 20);
    a.bl("inner");
    a.movz(0, 1);                                                           // inner does not come back here
    a.b("outer_out");
    a.label("outer_back");
    a.add_reg(0, 0, 20);
    a.label("outer_out");
    a.ldp(19, 20, 31, 16);
    a.ldp_post(29, 30, 31, 48);
    a.ret();

    a.label("inner");                                                       // inner(buffers, x): a longjmp comes here, and goes on from here to outer with 50 + x + 1
    a.stp_pre(29, 30, 31, -48);
    a.add(29, 31, 0);
    a.stp(19, 20, 31, 16);
    a.mov(19, 0);
    a.add(20, 1, 1);
    a.add(0, 19, 128);
    a.bl("save");
    a.cbnz(0, "inner_back");
    a.add(0, 19, 128);
    a.movz(1, 3);
    a.bl("deep");
    a.label("inner_back");
    a.add_reg(1, 0, 20);
    a.mov(0, 19);
    a.bl("leave");
    a.word(0xFFFFFFFF);                                                     // nobody comes back

    a.label("deep");                                                        // deep(buffer, n): n deeper, then back to inner with 50
    a.stp_pre(29, 30, 31, -32);
    a.add(29, 31, 0);
    a.stp(19, 20, 31, 16);
    a.mov(19, 0);
    a.movz(20, 0xBAD);
    a.cbz(1, "deep_enough");
    a.sub(1, 1, 1);
    a.bl("deep");
    a.label("deep_enough");
    a.mov(0, 19);
    a.movz(1, 50);
    a.bl("leave");
    a.word(0xFFFFFFFF);
    hand_guest::save_and_leave(a);

    return hand_guest::written(hand_guest::program("guest", a, {"visit", "outer", "inner", "deep", "save", "leave"}), argv[1]) ? 0 : 1;
}
