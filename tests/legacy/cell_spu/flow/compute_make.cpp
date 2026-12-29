// Every instruction that computes, loads or stores, several times and in a random order, in one long function. Three programs: `quick` as the tool makes it by itself, `flags` with the
// flags of single precision in FPSCR because it reads them, `exact` with single precision by integers.
#include "flow/random.hpp"

#include <algorithm>
#include <fstream>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
constexpr uint32_t kData = 0x20000;                 // 64 KiB that the program may write to, and nothing else is there

// Addresses are random too, but only inside of the data.
void memory(Assembler& a, Random& random) {
    const auto any = [&] { return int32_t(3 + random.below(125)); };
    const int32_t at = int32_t(kData + (random.below(0x1000) << 4));
    const bool store = random.one_in(2);
    switch (random.below(5)) {
        case 0: a.i(store ? Op::stqa : Op::lqa, any(), at); break;
        case 1:
            a.i(Op::ila, 2, at + int32_t(random.below(16)));
            a.i(store ? Op::stqd : Op::lqd, any(), (int32_t(random.below(64)) - 32) * 16, 2);
            break;
        case 2: a.i(store ? Op::stqr : Op::lqr, any(), int32_t(kData + (random.below(0x100) << 4)) - int32_t(a.here())); break;       // 128 KiB is as far as it reaches
        default:
            a.i(Op::ila, 2, at);
            a.i(Op::il, 1, int32_t(random.below(0x4000)) - 0x2000);
            a.i(store ? Op::stqx : Op::lqx, any(), 2, 1);
            break;
    }
}

bool make(const std::string& path, uint32_t address, uint32_t seed, bool fpscr) {
    Random random(seed);
    Assembler a(address);
    std::vector<Op> all;
    for (const Op op : computing(fpscr)) all.insert(all.end(), 6, op);
    for (size_t n = all.size(); n-- > 1; ) std::swap(all[n], all[random.below(uint32_t(n + 1))]);
    for (const Op op : all) {
        a.word(random_instruction(random, op, 3, 125));
        if (random.one_in(4)) memory(a, random);
        if (random.one_in(200)) a.i(Op::nop), a.i(Op::hbr, 8, 3), a.i(Op::mfspr, 5, 3), a.i(Op::mtspr, 3, 5), a.i(Op::lnop);
    }
    a.stop(0x100);
    const std::vector<uint8_t> file = a.elf(address, "compute");
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    return out.good();
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string folder = std::string(argv[1]) + "/";
    return make(folder + "quick.elf", 0x1000, 1, false) && make(folder + "flags.elf", 0x3000, 2, true) && make(folder + "exact.elf", 0x5000, 3, true) ? 0 : 1;
}
