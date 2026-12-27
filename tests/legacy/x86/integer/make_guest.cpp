// The guest of nue_test_legacy_x86_integer: make_guest <folder>. guest_<case>.hpp has the code, guest.toml what the tool is told.
#include "guest_atomic.hpp"
#include "guest_bits.hpp"
#include "guest_conditions.hpp"
#include "guest_flags.hpp"
#include "guest_forms.hpp"
#include "guest_muldiv.hpp"
#include "guest_partial.hpp"
#include "guest_shifts.hpp"
#include "guest_stack.hpp"
#include "guest_strings.hpp"
#include "guest_switch.hpp"
#include "guest_system.hpp"

#include "nue_legacy/x86/program.hpp"

using namespace integer_test;

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Guest tables(kSwitch);
    add_switch(tables);
    Guest a(0x11000);
    add_flags(a);
    add_conditions(a);
    add_partial(a);
    add_muldiv(a);
    add_shifts(a);
    add_bits(a);
    add_strings(a);
    add_stack(a);
    add_atomic(a);
    add_system(a);
    add_forms(a);
    a.labels.insert(tables.labels.begin(), tables.labels.end());
    a.functions.insert(a.functions.end(), tables.functions.begin(), tables.functions.end());
    const std::vector<std::string> all = a.functions;
    a.function("main");                                                                            // only so that they are found
    for (const std::string& name : all) a.call(name);
    a.ret();

    nue::legacy::x86::Program p;
    p.name = "guest";
    p.entry = a.at("main");
    a.finish();
    tables.finish();
    if (a.here() > kSwitch || tables.here() > kData) return std::fprintf(stderr, "the guest has grown over its tables: %08X\n", unsigned(a.here())), 1;
    p.sections.push_back({".text", a.base, uint32_t(a.out.size()), true, false, a.out});
    p.sections.push_back({".switch", tables.base, uint32_t(tables.out.size()), true, false, tables.out});
    p.sections.push_back({".data", kData, 0x1000, false, true, {}});
    std::string error;
    if (!save(p, std::string(argv[1]) + "/program", &error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
    std::FILE* names = std::fopen((std::string(argv[1]) + "/labels.txt").c_str(), "w");
    if (!names) return 1;
    for (const auto& [name, address] : a.labels) std::fprintf(names, "%08X %s\n", unsigned(address), name.c_str());
    std::fclose(names);
    return 0;
}
