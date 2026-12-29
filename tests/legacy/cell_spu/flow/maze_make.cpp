// Random programs: functions of random blocks that go to each other in every way there is, with calls, channels and stops in between. Nobody could say what they do, only that it is
// the same both ways. $80 counts down at every block, so each program comes to an end.
//
//   $0 link   $1 stack   $2 $4 $5 $83 to $85 scratch   $6 to $79 numbers   $80 how many blocks are left   $81, $82 mask and address of the data   $86 whether interrupts are on
//   $87 random numbers of the program itself, $88 and $89 of them. Without those most programs would end in a circle of a few blocks: every block has a way out to another one,
//   and every function one that returns.
#include "flow/random.hpp"
#include "nue_legacy/cell_spu/host.hpp"

#include <algorithm>
#include <fstream>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
constexpr int32_t kBlocks = 3000, kData = 0x10000, kMask = 0xFFF0;

struct Function {
    Label start{};
    std::vector<Label> blocks;
    bool frame = false;                             // it calls others, and keeps its link on the stack
};

class Maze {
public:
    explicit Maze(uint32_t seed) : random_(seed) {}
    Assembler& write() {
        // The interrupt handler, and then the beginning.
        a_.i(Op::ai, 90, 90, 1), a_.i(Op::wrch, WrEventAck, 90), a_.enabling(Op::iret);
        a_.skip_to(0x80);
        out_ = a_.label();
        for (int n = 0; n < 40; ++n) {
            Function f;
            f.start = a_.label(), f.frame = n == 0 || random_.below(3) != 0;
            for (uint32_t b = 0, count = 3 + random_.below(10); b < count; ++b) f.blocks.push_back(a_.label());
            functions_.push_back(f);
        }
        const Label on = a_.label();
        a_.i(Op::il, 80, kBlocks), a_.i(Op::ila, 81, kMask), a_.i(Op::ila, 82, kData);
        a_.to(Op::brz, 86, on);
        a_.to(Op::ila, 2, on);
        a_.enabling(Op::bi, 2);
        a_.bind(on);
        a_.call(functions_[0].start);
        a_.i(Op::ai, 6, 6, 1);
        a_.to(Op::br, on);
        for (const Function& f : functions_) function(f);
        a_.bind(out_);
        a_.stop(0x100);
        return a_;
    }

private:
    int32_t any() { return int32_t(6 + random_.below(74)); }
    const Function& other(bool leaf) {
        for (;;) if (const Function& f = random_.of(functions_); !leaf || !f.frame) return f;
    }

    void function(const Function& f) {
        a_.bind(f.start);
        if (f.frame) a_.i(Op::stqd, 0, 16, 1), a_.i(Op::stqd, 1, -32, 1), a_.i(Op::ai, 1, 1, -32);
        for (size_t b = 0; b < f.blocks.size(); ++b) {
            a_.bind(f.blocks[b]);
            a_.i(Op::ai, 80, 80, -1);                               // before the first call: functions that call each other in their first blocks would never get to it
            a_.to(Op::brz, 80, out_);
            for (uint32_t n = 1 + random_.below(6); n; --n) action(f);
            a_.i(Op::shli, 88, 87, 2), a_.i(Op::a, 87, 87, 88), a_.i(Op::ai, 87, 87, 77);           // times 5, plus 77
            a_.i(Op::rotmi, 88, 87, -20);
            a_.i(Op::andi, 89, 88, 15);
            a_.to(Op::brz, 89, random_.of(f.blocks));
            end(f, b + 1 == f.blocks.size());
        }
    }

    void action(const Function& f) {
        const uint32_t what = random_.below(100);
        if (what < 60) a_.word(random_instruction(random_, random_.of(all_), 6, 74));
        else if (what < 72) a_.i(Op::and_, 2, any(), 81), a_.i(random_.one_in(2) ? Op::lqx : Op::stqx, any(), 2, 82);
        else if (what < 75) a_.i(Op::rdch, any(), random_.one_in(2) ? RdInMbox : RdDec);
        else if (what < 78) a_.i(Op::wrch, random_.one_in(2) ? WrOutMbox : WrDec, any());
        else if (what < 79) a_.i(Op::rchcnt, any(), RdInMbox);
        else if (what < 80) a_.stop(int32_t(random_.below(2) ? 0x20 : 0x90));
        else if (what < 81) a_.i(random_.one_in(3) ? Op::sync : Op::dsync);
        else if (what < 82) a_.i(Op::heqi, any(), 77);
        else if (f.frame) call();
        else a_.i(Op::a, any(), any(), any());
    }
    void call() {
        const Label to = other(false).start;
        switch (random_.below(4)) {
            case 0: a_.to(Op::ila, 5, to), a_.i(Op::bisl, 0, 5); break;
            case 1: a_.to(Op::brasl, 0, to); break;
            default: a_.call(to); break;
        }
    }

    // How a block ends. `last`: nothing comes behind it.
    void end(const Function& f, bool last) {
        static const std::vector<Op> kDirect = {Op::brz, Op::brnz, Op::brhz, Op::brhnz}, kRegister = {Op::biz, Op::binz, Op::bihz, Op::bihnz};
        switch (last ? 3 : random_.below(10)) {
            case 0: a_.to(Op::br, random_.of(f.blocks)); break;
            case 1: table(f, false); break;
            case 2: table(f, true); break;
            case 3:                                                 // back
                give_back_frame(f);
                a_.back();
                break;
            case 4:                                                 // in another function: at its beginning, or anywhere when neither has a frame
                give_back_frame(f);
                if (f.frame || random_.one_in(2)) a_.to(Op::br, other(false).start);
                else a_.to(Op::br, random_.of(other(true).blocks));
                break;
            case 5: case 6: a_.to(random_.of(kDirect), any(), random_.of(f.blocks)); break;
            case 7: a_.to(Op::ila, 5, random_.of(f.blocks)), a_.i(random_.of(kRegister), any(), 5); break;
            case 8: if (!f.frame) a_.i(random_.of(kRegister), any(), 0); break;
            default: break;                                         // it runs on into the next one
        }
    }
    void give_back_frame(const Function& f) { if (f.frame) a_.i(Op::ai, 1, 1, 32), a_.i(Op::lqd, 0, 16, 1); }

    // A switch over four blocks, with their addresses or with their distances from the table.
    void table(const Function& f, bool relative) {
        a_.i(Op::andi, 2, random_.one_in(2) ? 88 : any(), 3);
        a_.i(Op::shli, 2, 2, 2);
        const uint32_t code = (relative ? 6 : 5) * 4, begin = a_.here() + (relative ? 4 : 0);        // of what follows, up to the table
        if (relative) a_.i(Op::brsl, 83, 4), a_.i(Op::ai, 83, 83, int32_t(code));
        else a_.i(Op::ila, 83, int32_t(begin + code));
        a_.i(Op::a, 84, 83, 2);
        a_.i(Op::lqx, 85, 83, 2);
        a_.i(Op::rotqby, 85, 85, 84);
        if (relative) a_.i(Op::a, 85, 83, 85);
        a_.i(Op::bi, 85);
        if (a_.here() != begin + code) std::printf("the table is not where the code looks for it\n"), std::exit(2);
        if (!relative) {
            for (int n = 0; n < 4; ++n) a_.word_of(random_.of(f.blocks));
            return;
        }
        // Only blocks that are there already have an address to subtract from, so these go by way of a branch each.
        for (uint32_t n = 0; n < 4; ++n) a_.word(16 + n * 4);
        for (int n = 0; n < 4; ++n) a_.to(Op::br, random_.of(f.blocks));
    }

    Random random_;
    Assembler a_{0};
    Label out_{};
    std::vector<Function> functions_;
    const std::vector<Op> all_ = computing(false);
};
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    for (uint32_t n = 0; n < 3; ++n) {
        Maze maze(n + 1);
        const std::vector<uint8_t> file = maze.write().elf(0x80, "maze");
        std::ofstream out(std::string(argv[1]) + "/maze" + std::to_string(n) + ".elf", std::ios::binary);
        out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
        if (!out.good()) return 1;
    }
    return 0;
}
