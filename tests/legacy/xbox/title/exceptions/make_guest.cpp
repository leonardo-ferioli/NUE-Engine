// A title that lives by exceptions: the frames and tables of the console's compiler, handlers with the interface of its C run time, and one function after the other. What each
// returns is compared by run.cpp, which has the same list.
#include "scenes.hpp"

#include "legacy/xbox/xbe_builder.hpp"

#include <fstream>

using namespace exceptions_title;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Title a;
    add_block_handler(a);
    add_state_handler(a);
    add_jumps(a);
    add_raisers(a);
    add_seh_scenes(a);
    add_cxx_scenes(a);
    add_jump_scenes(a);
    add_raise_exception(a);
    add_filters_that_continue(a);
    add_questions(a);
    a.function("nothing");
    a.ret();

    a.function("main");
    a.push(ebp);
    a.mov(ebp, esp);
    a.mov(eax, absolute(a.data.at("kernel.unwind")));                           // the functions above call through variables
    a.mov(a.at_variable("import.unwind"), eax);
    a.mov_eax("raise_exception");
    a.mov(a.at_variable("import.raise"), eax);
    a.mov_eax("nothing");
    a.mov(a.at_variable("import.mark"), eax);
    a.mov(eax, a.at_variable("case"));
    a.cmp(eax, imm(1));
    a.jcc(kZero, "main.unhandled");
    a.cmp(eax, imm(2));
    a.jcc(kZero, "main.bug_check");
    a.cmp(eax, imm(3));
    a.jcc(kZero, "main.every");
    a.run("except", {5, kTaken});
    a.run("except", {5, kGoOn});
    a.run("order", {kAny});
    a.run("order", {0});
    a.run("retry", {50});
    a.run("recursive", {2, 1});
    a.run("inside", {});
    a.run("divide", {100, -7});
    a.run("divide", {100, 0});
    a.run("repairs", {100});
    a.run("skips", {100});
    a.run("breaks", {41});
    a.run("status", {});
    a.run("catches", {0});
    a.run("catches", {7});
    a.run("outside", {"again", 10});
    a.run("outside", {"rethrows", 7});
    a.run("outside", {"throws_thing", 3});
    a.run("rounds", {100});
    a.run("nested", {3});
    a.run("jump_back", {5});
    a.run("jump_far", {2, 1});
    a.run("jump_loop", {10});
    a.run("mixed", {5});
    a.run("looks", {});
    a.push(uint32_t(2));
    a.kernel("leave");

    a.label("main.unhandled");
    a.push(0xE0000009u);
    a.push(uint32_t(5));
    a.call("except");
    a.label("main.unhandled.back");
    a.push(uint32_t(3));
    a.kernel("leave");

    a.label("main.bug_check");
    for (const uint32_t n : {4u, 3u, 2u, 1u, 0xDEADu}) a.push(n);
    a.kernel("bug_check");

    a.label("main.every");                                                      // never: so that each function has somebody who calls it
    for (const std::string& s : a.scenes) a.call(s);
    a.call("raise_exception");
    a.call("nothing");
    a.push(uint32_t(4));
    a.kernel("leave");

    a.program();                                                                // puts code and data together
    xbox_test::XbeBuilder x;
    x.section(".text", a.base, a.out, xbox_test::kCode);
    x.section(".data", a.data.base, a.data.out, xbox_test::kData);
    x.entry = a.at("main");
    x.imports = a.data.at("kernel");
    const std::vector<uint8_t> file = x.build();
    std::ofstream out(std::string(argv[1]) + "/guest.xbe", std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    out.close();
    std::ofstream names(std::string(argv[1]) + "/labels.txt");
    for (const auto& [name, address] : a.labels) names << std::hex << address << ' ' << name << '\n';
    names.close();
    return out && names ? 0 : 1;
}
