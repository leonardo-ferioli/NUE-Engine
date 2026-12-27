// The guests of guests.hpp as cartridges for nue_sm83_recomp, one `sm83_<name>.toml` each, two more of its own (hooks and names; one bank in both windows), and the files that the tool has to refuse.
#include "asm/assembler.hpp"
#include "emit_guests.hpp"
#include "emit_support.hpp"
#include "guests.hpp"

using namespace nue::legacy::sm83::test;

// What cannot be read off the program: which bank is shown when it goes to 4000, where a table is, what the stack holds. A port learns it from the report and from traces.
static std::string known(const std::string& name, const Assembler& a) {
    const auto place = [&](const char* label) { char text[40]; std::snprintf(text, sizeof text, "\nbank = 0\naddress = 0x%04X\n", a.label(label)); return std::string(text); };
    if (name == "far_call") return entry(2, 0x4000) + entry(3, 0x4000);
    if (name == "table") return "\n[[jump_table]]\nbank = 0\naddress = 0x0156\nentries = 3\n";
    if (name == "inline_arguments") return "\n[[inline_arguments]]" + place("take") + "bytes = 3\n";
    if (name == "push_ret") return "\n[[entry]]" + place("there");
    if (name == "own_bank_switch") return entry(1, 0x4000) + entry(2, 0x4003);
    if (name == "straddle") return entry(3, 0x4001);
    if (name == "halt_bug") return entry(0, 0x015C);               // the operand of LD C,41, which becomes an instruction when its opcode has been read twice
    return {};
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = std::string(argv[1]) + "/";
    bool good = true;
    const auto guest = [&](const std::string& name, const char* source, const std::string& more) {
        Assembler a(4);
        a.assemble(source);
        // Programs of a few instructions: the tool takes a cartridge with fewer than 16 for something else, and says so as a warning.
        good = good && write_bytes(folder + name + ".gb", a.rom()) && write_text(folder + name + ".toml", configuration(name, a.rom()) + "allow_unresolved = true\n" + more);
    };
    for (const Guest& g : kGuests) {
        Assembler a(4);
        a.assemble(g.source);
        guest("sm83_" + std::string(g.name), g.source, known(g.name, a));
    }
    guest("sm83_hooked", kGuests[0].source, entry(0, kMul, "mul") + entry(0, kNext, "mul.next-bit") + "\n[[hook]]\nbank = 0\naddress = 0x015B\nfunction = \"sm83_test_hook_mul\"\n" +
          "\n[[hook]]\nbank = 0\naddress = 0x0161\nfunction = \"sm83_test_hook_next\"\n");
    guest("sm83_views", kViews, entry(1, 0x0150, "low") + entry(1, 0x4150, "high"));

    // One mistake each.
    std::vector<uint8_t> rom = make_rom(kGuests[1].source, 4);
    rom[0x0200] = 0xD3;                                            // no such opcode
    good = good && write_bytes(folder + "refused.gb", rom);
    const std::string right = "[main]\nrom = \"refused.gb\"\noutput = \"refused\"\nname = \"refused\"\n";
    good = good && write_text(folder + "refused_entry.toml", right + entry(0, 0x0200)) && write_text(folder + "refused_bank.toml", right + entry(9, 0x4000));
    good = good && write_text(folder + "refused_hook.toml", right + "\n[[hook]]\naddress = 0x0208\nfunction = \"f\"\n") && write_text(folder + "refused_key.toml", right + "\n[[entry]]\nadress = 0x0150\n");
    good = good && write_text(folder + "missing_rom.toml", "[main]\nrom = \"nothing.gb\"\n") && write_text(folder + "wrong_rom.toml", right + "rom_hash = \"0123456789abcdef\"\n");
    if (!good) std::printf("cannot write in %s\n", folder.c_str());
    return good ? 0 : 1;
}
