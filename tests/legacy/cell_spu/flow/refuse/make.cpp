// Programs and configurations that nue_spu_recomp has to refuse. guests.cmake says what it has to say about each.
#include "nue_legacy/cell_spu/host.hpp"
#include "spu_asm.hpp"

#include <fstream>
#include <functional>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
std::string folder;

void write(const std::string& name, const std::vector<uint8_t>& bytes) {
    std::ofstream out(folder + name, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
}
void configure(const std::string& name, const std::string& file, const std::string& more) {
    std::ofstream(folder + name + ".toml", std::ios::binary) << "[main]\nfile = \"" << file << "\"\nout = \"" << name << "\"\n" << more << "\n";
}
// A program file at 0x100 with a configuration of the same name.
void program(const std::string& name, const std::function<void(Assembler&)>& code) {
    Assembler a(0x100);
    code(a);
    write(name + ".elf", a.elf(0x100));
    configure(name, name + ".elf", "");
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    folder = std::string(argv[1]) + "/";
    program("word", [](Assembler& a) { a.i(Op::il, 3, 1), a.word(0x00800000); });
    program("away", [](Assembler& a) { a.i(Op::br, 0x1F000); });
    program("call_away", [](Assembler& a) { a.i(Op::nop), a.i(Op::brsl, 0, 0x1F000), a.stop(1); });
    program("runs_on", [](Assembler& a) { a.i(Op::nop), a.i(Op::nop); });
    program("channel", [](Assembler& a) { a.i(Op::rdch, 3, WrSRR0), a.stop(1); });

    Assembler good(0x100);
    good.i(Op::nop), good.stop(1);
    const std::vector<uint8_t> elf = good.elf(0x100), raw = good.bytes();
    write("good.elf", elf);
    write("good.bin", raw);
    write("half.elf", {elf.begin(), elf.begin() + 60});
    std::vector<uint8_t> other = elf;
    other[19] = 21;                                                 // a PPU's
    write("ppu.elf", other);
    configure("missing", "nowhere.elf", "");
    configure("damaged", "half.elf", "");
    configure("ppu", "ppu.elf", "");
    configure("no_address", "good.bin", "");
    configure("two_addresses", "good.elf", "address = 0x100");
    configure("segment", "good.elf", "segments = [1]");
    configure("large", "good.bin", "address = 0x3FFFC");
    configure("entry", "good.elf", "entry = 0x3000");
    configure("bad_key", "good.elf", "relocateable = true");
    configure("bad_value", "good.elf", "entry = 0x102");
    configure("bad_name", "good.elf", "name = \"two words\"");
    configure("bad_table", "good.elf", "[[tables]]\nat = 0x100");
    configure("half_table", "good.elf", "[[table]]\nat = 0x100");
    configure("no_branch", "good.elf", "[[table]]\nat = 0x100\nlabels = [0x104]");
    std::ofstream(folder + "no_file.toml", std::ios::binary) << "[main]\nout = \"x\"\n";
    return 0;
}
