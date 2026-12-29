// Functions that go on in one another until x0 is 0; x1 counts. A script interpreter that jumps from operation to operation looks like this.
#include "a64/landing/maker.hpp"

using namespace arm_test;

static A64Asm a;
static void through(const std::string& slot) { a.adrp(9, slot); a.ldr_page(9, 9, slot); a.br(9); }
// One step, or the end: the count in x0, and on to the host function `look`, which returns for all of them.
static void step(const std::string& name, uint32_t by) {
    a.label(name);
    a.cbnz(0, name + "_on");
    a.b("finish");
    a.label(name + "_on");
    a.sub(0, 0, 1);
    a.add(1, 1, by);
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const char* const kSlots[] = {"look", "to br_one", "to br_two", "to stub_one", "to stub_two", "to waits", "to hop"};
    for (uint32_t n = 0; n < 7; ++n) a.place(kSlots[n], hand_guest::kData + n * 8);
    a.word(0);
    a.word(0x1000);
    a.label("run");                                                         // run(n, function): look(), then on to function(n, 0) in its own place
    a.stp_pre(29, 30, 31, -48);
    a.stp(19, 20, 31, 16);
    a.mov(19, 0);
    a.mov(20, 1);
    a.adrp(9, "look");
    a.ldr_page(9, 9, "look");
    a.blr(9);
    a.mov(0, 19);
    a.mov(9, 20);
    a.movz(1, 0);
    a.movz(2, 0);
    a.ldp(19, 20, 31, 16);
    a.ldp_post(29, 30, 31, 48);
    a.br(9);
    a.label("finish");
    through("look");

    step("b_one", 1);
    a.b("b_two");
    step("b_two", 2);
    a.b("b_one");
    step("br_one", 1);
    through("to br_two");
    step("br_two", 2);
    through("to br_one");
    step("stub_one", 1);
    a.b("stub two");
    step("stub_two", 2);
    a.b("stub one");
    for (const char* name : {"one", "two"}) {                               // as the linker makes them for functions of other modules
        const std::string slot = std::string("to stub_") + name;
        a.label(std::string("stub ") + name);
        a.adrp(16, slot);
        a.ldr_page(17, 16, slot);
        a.add_page(16, 16, slot);
        a.br(17);
    }
    // A function with a place to come back to, so that its body stands in a try block: the jump has to leave that first. x2 is 0, and `save` is never called.
    step("waits", 1);
    a.stp_pre(29, 30, 31, -160);
    a.cbz(2, "waits_over");
    a.add(0, 31, 32);
    a.bl("save");
    a.label("waits_over");
    a.ldp_post(29, 30, 31, 160);
    through("to waits");
    // In turns with a function of the host that jumps on by a64_go.
    step("to_host", 1);
    through("to hop");
    hand_guest::save_and_leave(a);

    return hand_guest::written(hand_guest::program("guest", a, {"run", "finish", "b_one", "b_two", "br_one", "br_two", "stub_one", "stub_two", "waits", "to_host", "save", "leave"},
                                                   {{"to stub_one", "stub_one", false}, {"to stub_two", "stub_two", false}}), argv[1]) ? 0 : 1;
}
