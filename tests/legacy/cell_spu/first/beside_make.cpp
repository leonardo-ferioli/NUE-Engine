// Two programs that know nothing of each other, for the two functions of cmake/recompile.cmake.
#include "spu_asm.hpp"

#include <fstream>
#include <utility>

int main(int argc, char** argv) {
    using namespace nue::legacy::cell_spu;
    using namespace nue::legacy::cell_spu::test;
    if (argc != 2) return 2;
    Assembler guest(0x100), helper(0x200);
    guest.i(Op::ai, 3, 3, 1), guest.stop(0x101);
    helper.i(Op::shli, 3, 3, 1), helper.stop(0x102);
    bool good = true;
    for (const auto& [name, code] : {std::pair("guest", &guest), std::pair("helper", &helper)}) {
        const std::vector<uint8_t> file = code->elf(code->base(), name);
        std::ofstream out(std::string(argv[1]) + "/" + name + ".elf", std::ios::binary);
        out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
        good = good && out.good();
    }
    return good ? 0 : 1;
}
