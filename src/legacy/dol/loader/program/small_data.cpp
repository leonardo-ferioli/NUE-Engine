// The first thing `__start` does is a call of __init_registers, which is made of pairs:
//
//   lis r1, stack@h; ori r1, r1, stack@l;  lis r2, _SDA2_BASE_@h; ori r2, r2, _SDA2_BASE_@l;  lis r13, _SDA_BASE_@h; ori r13, r13, _SDA_BASE_@l;  blr
//
// Later libraries clear all registers before that, and home-made programs do it in __start itself, some with addi. So the code is followed from the entry, through calls
// and jumps and past conditional branches, until both are whole and a call or a return comes. Only what makes a constant is looked at.
#include "program/small_data.hpp"

#include "read.hpp"

namespace nue::legacy::dol::loader {
namespace {
constexpr uint32_t kReturn = 0x4E800020, kLongest = 1024, kDeepest = 8;

enum class State { unknown, number, upper, whole };      // whole: a lower half was put to an upper one
struct Register { uint32_t value = 0; State state = State::unknown; };
}  // namespace

Bases small_data_bases(const ppc::Program& program) {
    Register r[32];
    uint32_t returns[kDeepest], depth = 0, at = program.entry;
    const auto found = [&] { return r[2].state == State::whole && r[13].state == State::whole; };
    for (uint32_t n = 0; n < kLongest; ++n) {
        const std::span<const uint8_t> bytes = program.bytes(at, 4);
        if (bytes.empty()) break;
        const uint32_t w = be32(bytes, 0), op = w >> 26, d = w >> 21 & 31, a = w >> 16 & 31, immediate = w & 0xFFFF, negative = 0u - (immediate >> 15);
        const uint32_t with_sign = negative << 16 | immediate;
        at += 4;
        if (op == 18) {                                                         // b, bl
            const uint32_t distance = uint32_t(int32_t(w << 6) >> 6) & ~3u, to = w & 2 ? distance : at - 4 + distance;
            if (w & 1) {
                if (found()) break;
                if (depth == kDeepest) continue;                                // past it
                returns[depth++] = at;
            }
            at = to;
        } else if (w == kReturn) {
            if (found() || depth == 0) break;
            at = returns[--depth];
        } else if (op == 14 || op == 15 || op == 24 || op == 25) {              // addi, addis (with r0 they are li and lis), ori, oris: these two write their second register
            const bool upper = op == 15 || op == 25, add = op == 14 || op == 15;
            const uint32_t half = upper ? immediate << 16 : add ? with_sign : immediate;
            const Register from = !add ? r[d] : a ? r[a] : Register{0, State::number};
            Register& to = r[add ? d : a];
            to.value = add ? from.value + half : from.value | half;
            to.state = from.state == State::unknown ? State::unknown : upper ? State::upper : from.state == State::upper ? State::whole : State::number;
        }
    }
    return found() ? Bases{r[2].value, r[13].value} : Bases{};
}

}  // namespace nue::legacy::dol::loader
