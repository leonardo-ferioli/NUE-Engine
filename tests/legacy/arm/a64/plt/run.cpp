// Two recompiled modules that call each other, linked as a console's loader links them, also when one of them goes and comes back somewhere else.
#include "plugin.h"
#include "title.h"

#include "a64/landing/hand.hpp"

#include <memory>

using namespace hand;

static std::filesystem::path g_folder;

struct Linker {
    A64Code code;
    std::vector<const Loaded*> loaded;
    uint64_t next = 0x7F0000001000;
    void load(const Loaded& l) { code.attach(l.module(), l.base); loaded.push_back(&l); }
    // A name to the function of another module, to 0 when it may be missing, and else to an address that has a name and no function.
    void link(const Loaded& l) {
        for (const Import& i : l.program.imports) {
            uint64_t to = 0;
            for (const Loaded* other : loaded) for (const Function& f : other->program.functions) if (f.name == i.name && !to) to = other->base + f.address;
            if (!to && !i.weak) code.name(to = next += 16, "\"" + i.name + "\", which " + l.program.name + " imports and nobody has");
            poke(l.base + i.slot, to);
        }
    }
};

TEST_CASE(both_ways) {
    Linker k;
    const Loaded title(g_folder, "title", title_module), plugin(g_folder, "plugin", plugin_module);
    CHECK_EQ(title.program.imports.size(), 4u);
    k.load(title);
    k.load(plugin);
    k.link(title);
    k.link(plugin);
    Thread t(k.code);
    CHECK_EQ(a64_call<uint64_t>(t.c, title.at("start"), 7), 7 * 3 + 10 + 1u);
    CHECK_EQ(a64_call<uint64_t>(t.c, title.at("ping"), 0), 0u);
    CHECK_EQ(a64_call<uint64_t>(t.c, title.at("ping"), 5), 1 + 100 + 1 + 100 + 1u);
    CHECK_EQ(a64_call<uint64_t>(t.c, title.at("ping"), 1000), 500 * 101u);
    CHECK_EQ(a64_call<uint64_t>(t.c, title.at("optional"), 7), 12u);
}
TEST_CASE(a_missing_module) {
    Linker k;
    const Loaded title(g_folder, "title", title_module);
    k.load(title);
    k.link(title);
    Thread t(k.code);
    CHECK_EQ(peek<uint64_t>(title.base + 0x1010), 0u);                      // the weak one
    CHECK_EQ(a64_call<uint64_t>(t.c, title.at("optional"), 7), 77u);
    const std::string said = stopped([&] { a64_call(t.c, title.at("unlucky")); });
    CHECK(has(said, "\"lost\", which title imports and nobody has"));
    const std::string from = "called from title+0x";                        // and who asked: behind the bl in `unlucky`
    const size_t at = said.find(from);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) CHECK_EQ(title.base + std::strtoull(said.c_str() + at + from.size(), nullptr, 16), title.at("unlucky") + 20);
}
// NROs: unloaded, loaded somewhere else, linked again.
TEST_CASE(a_module_that_moves) {
    Linker k;
    const Loaded title(g_folder, "title", title_module);
    k.load(title);
    Thread t(k.code);
    std::vector<std::unique_ptr<Loaded>> places;
    for (int n = 0; n < 4; ++n) places.push_back(std::make_unique<Loaded>(g_folder, "plugin", plugin_module));
    for (int n = 0; n < 40; ++n) {
        const Loaded& plugin = *places[size_t(n) % places.size()];
        k.load(plugin);
        k.link(title);
        k.link(plugin);
        CHECK_EQ(plugin_image, plugin.base);
        CHECK_EQ(a64_call<uint64_t>(t.c, title.at("start"), n), uint64_t(n * 3 + 11));
        CHECK_EQ(a64_call<uint64_t>(t.c, title.at("ping"), 20), 1010u);
        k.code.detach(plugin.module());
        k.loaded.pop_back();
        const std::string said = stopped([&] { a64_call(t.c, title.at("start"), n); });                     // the title still has the old address
        CHECK(has(said, "no translated code begins, 0x"));
        t.c.x[31] = t.top();
    }
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    g_folder = argv[1];
    RUN(both_ways);
    RUN(a_missing_module);
    RUN(a_module_that_moves);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
