// Programs whose pipelines are not the same along every path, and programs that go where their code does not say: written out, for make_paths.cpp to have translated and for test_paths.cpp to run.
#pragma once

#include "../vu/assembler.hpp"

#include <string>
#include <vector>

namespace vu_test {

struct PathProgram {
    std::string name;
    unsigned unit = 1;
    uint32_t at = 0;                                             // where it is loaded and started
    bool goes_on = false;                                        // it is started again where it ended: MSCNT
    Program program = {};
    std::vector<uint32_t> targets = {};                          // what a port would have collected
};

inline constexpr uint32_t kTableAt = 0x400, kCaseBytes = 3 * 8, kFirstCase = kTableAt + 4 * 8, kKnownCases = 2, kCases = 3;

inline const std::vector<PathProgram>& path_programs() {
    static const std::vector<PathProgram> all = [] {
        std::vector<PathProgram> list;
        const auto add = [&](const char* name) -> Program& {
            list.push_back({name});
            list.back().at = 0x40 * uint32_t(list.size());
            return list.back().program;
        };
        {   // The flags at `join` are of another sum on each way: three pairs back, or four
            Program& p = add("flags");
            const int other = p.label(), join = p.label();
            p(ADD(xyzw, 0, 1, 2));
            p(CLIP(1, 2));
            p(IBNE(1, 0, other));
            p(SUB(xyzw, 0, 1, 2));
            p(B(join));
            p(CLIP(2, 3));
            p.mark(other);
            p(ADD(xyzw, 0, 2, 2));
            p.nops(3);
            p.mark(join);
            for (uint32_t n = 0; n < 4; ++n) {
                p(FMOR(2 + 3 * n, 0));
                p(FSOR(3 + 3 * n, 0));
                p(FCGET(4 + 3 * n));
            }
            p.end();
        }
        {   // DIV at T: Q is the old one for the pair at T + 6 and the new one at T + 7
            Program& p = add("quotient");
            p(DIV(0, lane_w, 1, lane_x));
            p.nops(5);
            p(MULq(xyzw, 2, 1));
            p(MULq(xyzw, 3, 1));
            p.end();
        }
        {   // From the second round on, the sum finds the quotient of the round before
            Program& p = add("quotient_in_a_loop");
            p(IADDIU(1, 0, 5));
            const int again = p.here();
            p(ADDq(xyzw, 2, 2), DIV(0, lane_w, 1, lane_x));
            p(ADDq(x, 3, 3));
            p(ISUBIU(1, 1, 1));
            p(ADD(xyzw, 1, 1, 1));
            p(IBNE(1, 0, again));
            p(FSOR(4, 0));
            p.end();
        }
        {   // One piece of code, called from two places, and each time back to where it came from
            Program& p = add("subroutine");
            const int called = p.label();
            p(MULA(xyzw, 1, 1), BAL(15, called));
            p(IADDIU(3, 0, 1));
            p(FMOR(6, 0));
            p(ADD(xyzw, 0, 2, 2), BAL(15, called));
            p(IADDIU(3, 3, 2));
            p(FMOR(7, 0));
            p.end();
            p.mark(called);
            p(IADD(4, 4, 3));
            p(JR(15));
            p(MADD(xyzw, 2, 1, 1), IADDIU(5, 5, 1));
        }
        {   // The register of the jump comes from the data memory. Three cases; the port has seen two of them
            Program& p = add("table");
            list.back().at = kTableAt;
            for (uint32_t n = 0; n < kKnownCases; ++n) list.back().targets.push_back(kFirstCase + n * kCaseBytes);
            p(ILW(x, 1, 0, 2));
            p(MUL(xyzw, 2, 1, 1), DIV(0, lane_w, 1, lane_x));
            p(JR(1));
            p(ADD(xyzw, 0, 1, 1));
            for (uint32_t n = 0; n < kCases; ++n) {
                p(FMOR(3, 0));
                p(ADDq(xyzw, 3, 2) | E_BIT, IADDIU(4, 0, n + 1));
                p(FSOR(5, 0));
            }
        }
        {   // Its first two pairs are the last two of the code memory
            Program& p = add("around_the_end");
            list.back().at = 0x3FF0;
            const int again = p.here();
            p(IADDIU(1, 1, 1));
            p(ADD(xyzw, 0, 1, 1), IADDIU(2, 2, 2));
            p(IADDIU(3, 3, 4));
            p(FMOR(4, 0));
            p(IADDIU(5, 0, 9));
            p(FMOR(6, 0));
            p(IBLTZ(1, again));
            p(IADDIU(1, 1, 0x7FF));
            p.end();
        }
        {   // Started once, and then where it ended: in the middle, and from there at its beginning again
            Program& p = add("goes_on");
            list.back().goes_on = true;
            const int start = p.here();
            p(ADD(xyzw, 2, 2, 1), IADDIU(1, 1, 1));
            p(ADDq(xyzw, 3, 3), DIV(2, lane_x, 1, lane_x));
            p.end();
            p(IADDIU(1, 1, 0x10));
            p(FSOR(2, 0));
            p(MULq(xyzw, 4, 1), B(start));
            p(CLIP(4, 1));
        }
        {   // Packets one after the other, with everything on its way while the program is held up. The length of the first is a matter of the data
            Program& p = add("packets");
            p(IADDIU(1, 0, 0x10));
            p(IADDIU(2, 0, 0x100));
            p(ADD(xyzw, 6, 1, 1), DIV(0, lane_w, 1, lane_x));
            p(CLIP(1, 1), ESADD(1));
            p(SUB(xyzw, 0, 1, 1), XGKICK(1));
            p(ADD(xyzw, 7, 1, 1), SQ(xyzw, 6, 0x20, 0));         // part of the packet if it is long enough
            p(MUL(xyzw, 0, 1, 1), XGKICK(2));
            p(ADDq(xyzw, 3, 7), FMOR(3, 0));                     // the one that waits
            p(ADDq(xyzw, 4, 0), FSOR(4, 0));
            p(MFP(xyzw, 5));
            p(IADDIU(5, 5, 1));
            p(XGKICK(1));
            p(FCGET(6));
            p(SQ(xyzw, 3, 0x21, 0));
            p(XGKICK(2));
            p.end();
            p.nops(1);
        }
        {   // The last pair sends a packet
            Program& p = add("a_packet_at_the_end");
            p(IADDIU(1, 0, 0x10));
            p(XGKICK(1));
            p(NOP | E_BIT);
            p(ADD(xyzw, 2, 1, 1), XGKICK(1));
        }
        {   // Unit 0: a list goes through a matrix in its registers, the sum of it to a register of unit 1
            Program& p = add("of_unit_0");
            list.back().unit = 0;
            p(XITOP(1));
            p(IADDIU(3, 0, 0x405));                              // vf5 of unit 1
            const int again = p.here();
            p(LQI(xyzw, 10, 2));
            p(ISUBIU(1, 1, 1));
            p(MULAbc(xyzw, 1, 10, lane_x));
            p(MADDAbc(xyzw, 2, 10, lane_y));
            p(MADDAbc(xyzw, 3, 10, lane_z));
            p(MADDbc(xyzw, 11, 4, 10, lane_w));
            p(IBGTZ(1, again));
            p(ADD(xyzw, 12, 12, 11));
            p(CLIP(11, 11), SQ(xyzw, 12, 0, 3));
            p(LQ(xyzw, 13, 0, 3));
            p(FSOR(4, 0));
            p.end();
        }
        return list;
    }();
    return all;
}

// By its name. A copy, for Program fills in its branches when it is asked for its words
inline PathProgram path_program(const char* name) {
    for (const PathProgram& p : path_programs()) if (p.name == name) return p;
    std::printf("no program is called %s\n", name);
    std::exit(1);
}

}  // namespace vu_test
