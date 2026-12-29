// Two modules as a linker makes them: a call of a function of another module goes to a stub, which jumps to the address in a slot, and the loader fills the slots.
#include "a64/landing/maker.hpp"

using namespace arm_test;

static void stub(A64Asm& a, const std::string& name) {
    a.label("stub " + name);
    a.adrp(16, "slot " + name);
    a.ldr_page(17, 16, "slot " + name);
    a.add_page(16, 16, "slot " + name);
    a.br(17);
}
static void enter(A64Asm& a) { a.stp_pre(29, 30, 31, -32); a.add(29, 31, 0); a.str(19, 31, 16); }
static void leave(A64Asm& a) { a.ldr(19, 31, 16); a.ldp_post(29, 30, 31, 32); a.ret(); }

int main(int argc, char** argv) {
    if (argc != 2) return 2;

    A64Asm t;
    t.word(0);
    t.word(0x1000);
    for (const char* name : {"twist", "pong", "extra", "lost"}) t.place(std::string("slot ") + name, hand_guest::kData + (name[0] == 't' ? 0 : name[0] == 'p' ? 8 : name[0] == 'e' ? 16 : 24));
    t.label("start");                                                       // start(x): twist(x) + 1
    enter(t);
    t.bl("stub twist");
    t.add(0, 0, 1);
    leave(t);
    t.label("triple");                                                      // triple(x), which the plugin calls
    t.add_lsl(0, 0, 0, 1);
    t.ret();
    t.label("ping");                                                        // ping(n): n ? pong(n - 1) + 1 : 0. The two modules call each other
    enter(t);
    t.cbz(0, "ping_out");
    t.sub(0, 0, 1);
    t.bl("stub pong");
    t.add(0, 0, 1);
    t.label("ping_out");
    leave(t);
    t.label("optional");                                                    // optional(x): extra ? extra(x) : 77, as the guest's compiler asks for a weak symbol
    enter(t);
    t.mov(19, 0);
    t.adrp(8, "slot extra");
    t.ldr_page(8, 8, "slot extra");
    t.cbz(8, "optional_none");
    t.mov(0, 19);
    t.blr(8);
    t.b("optional_out");
    t.label("optional_none");
    t.movz(0, 77);
    t.label("optional_out");
    leave(t);
    t.label("unlucky");                                                     // unlucky(): lost(), which nobody has
    enter(t);
    t.movz(0, 5);
    t.bl("stub lost");
    leave(t);
    for (const char* name : {"twist", "pong", "lost"}) stub(t, name);

    A64Asm p;
    p.word(0);
    p.word(0x1000);
    p.place("slot triple", hand_guest::kData + 0x40);
    p.place("slot ping", hand_guest::kData + 0x48);
    p.label("twist");                                                       // twist(x): triple(x) + 10
    enter(p);
    p.bl("stub triple");
    p.add(0, 0, 10);
    leave(p);
    p.label("pong");                                                        // pong(n): n ? ping(n - 1) + 100 : 0
    enter(p);
    p.cbz(0, "pong_out");
    p.sub(0, 0, 1);
    p.bl("stub ping");
    p.add(0, 0, 100);
    p.label("pong_out");
    leave(p);
    p.label("extra");
    p.add(0, 0, 5);
    p.ret();
    stub(p, "triple");
    stub(p, "ping");

    const auto title = hand_guest::program("title", t, {"start", "triple", "ping", "optional", "unlucky"},
                                           {{"slot twist", "twist", false}, {"slot pong", "pong", false}, {"slot extra", "extra", true}, {"slot lost", "lost", false}});
    const auto plugin = hand_guest::program("plugin", p, {"twist", "pong", "extra"}, {{"slot triple", "triple", false}, {"slot ping", "ping", false}});
    return hand_guest::written(title, argv[1]) && hand_guest::written(plugin, argv[1]) ? 0 : 1;
}
