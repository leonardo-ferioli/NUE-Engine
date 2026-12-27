// An instruction of VFPv2 by its text, as an assembler has it, over registers and the exact model of the arithmetic (model.hpp). It shares nothing with the decoder, the emitter and
// vfp.h: cases.inc has the texts from LLVM.
#pragma once
#include "a32/vfp/model.hpp"

#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace vfp_test {

struct Case { uint32_t word; const char* text; };
inline constexpr Case kCases[] = {
#include "a32/vfp/cases.inc"
};

struct State {
    uint32_t s[32] = {}, r[16] = {}, fpscr = 0;
    uint32_t n = 0, z = 0, c = 0, v = 0;
};

class Line {
public:
    explicit Line(const std::string& text) {                                    // "vcvteq.f64.s32 d0, s1"
        const size_t space = text.find(' ');
        std::vector<std::string> parts = split(text.substr(0, space), ".");
        name_ = parts[0];
        types_.assign(parts.begin() + 1, parts.end());
        if (!known(name_)) { condition_ = name_.substr(name_.size() - 2); name_.resize(name_.size() - 2); }
        for (const std::string& t : split(text.substr(space + 1), ", ")) operands_.push_back(operand(t));
    }
    // False: a text that this class does not know.
    bool run(State& s) const {
        if (!holds(s)) return true;
        const size_t count = operands_.size();
        const std::string shape = kinds();
        if (name_ == "vmsr") { s.fpscr = s.r[operands_[1].number] & 0xF3F79F9F; return true; }                      // the bits that the register has
        if (name_ == "vmrs") {
            if (operands_[0].kind == 'r') { s.r[operands_[0].number] = s.fpscr; return true; }
            s.n = s.fpscr >> 31;
            s.z = s.fpscr >> 30 & 1;
            s.c = s.fpscr >> 29 & 1;
            s.v = s.fpscr >> 28 & 1;
            return true;
        }
        if (name_ == "vmov" && shape.find('r') != std::string::npos) return moves(s, shape);
        Vfp unit(s.fpscr);
        bool good = true;
        if (name_ == "vcmp" || name_ == "vcmpe") {
            const Format f = format(types_[0]);
            unit.compare(f, read(s, operands_[0]), operands_[1].kind == '#' ? 0 : read(s, operands_[1]), name_ == "vcmpe");
        } else if (name_ == "vcvt" || name_ == "vcvtr") {
            const uint64_t m = read(s, operands_[1]);
            if (types_[0][0] != 'f') write(s, operands_[0], unit.to_integer(format(types_[1]), m, types_[0][0] == 's', name_ == "vcvtr"));
            else if (types_[1][0] != 'f') write(s, operands_[0], unit.from_integer(format(types_[0]), uint32_t(m), types_[1][0] == 's'));
            else write(s, operands_[0], unit.between(format(types_[0]), format(types_[1]), m));
        } else good = count >= 2 && vector(s, unit);
        s.fpscr = unit.fpscr;
        return good;
    }

private:
    struct Operand { char kind = 0; uint32_t number = 0, half = 0; };           // s, d, r, # or F for a status register; half: of d1[1]

    static std::vector<std::string> split(const std::string& text, const char* by) {
        std::vector<std::string> out;
        size_t at = 0;
        for (size_t end; (end = text.find(by, at)) != std::string::npos; at = end + std::strlen(by)) out.push_back(text.substr(at, end - at));
        out.push_back(text.substr(at));
        return out;
    }
    static Operand operand(const std::string& t) {
        Operand o;
        o.kind = t == "fpscr" || t == "apsr_nzcv" ? 'F' : t[0];
        if (o.kind != 'F') o.number = uint32_t(std::atoi(t.c_str() + 1));
        if (const size_t bracket = t.find('['); bracket != std::string::npos) o.half = uint32_t(t[bracket + 1] - '0');
        return o;
    }
    static bool known(const std::string& name) {
        for (const char* const n : {"vmla", "vmls", "vnmla", "vnmls", "vmul", "vnmul", "vadd", "vsub", "vdiv", "vmov", "vabs", "vneg", "vsqrt", "vcmp", "vcmpe", "vcvt", "vcvtr", "vmsr", "vmrs"})
            if (name == n) return true;
        return false;
    }
    std::string kinds() const { std::string k; for (const Operand& o : operands_) k += o.kind; return k; }
    static Format format(const std::string& type) { return type == "f64" ? kDouble : kSingle; }
    bool holds(const State& s) const {
        if (condition_.empty()) return true;
        if (condition_ == "eq") return s.z;
        if (condition_ == "ne") return !s.z;
        if (condition_ == "gt") return !s.z && s.n == s.v;
        return s.n != s.v;                                                      // lt
    }
    static uint64_t read(const State& s, const Operand& o) { return o.kind == 'd' ? uint64_t(s.s[2 * o.number + 1]) << 32 | s.s[2 * o.number] : s.s[o.number]; }
    static void write(State& s, const Operand& o, uint64_t v) {
        if (o.kind != 'd') { s.s[o.number] = uint32_t(v); return; }
        s.s[2 * o.number] = uint32_t(v);
        s.s[2 * o.number + 1] = uint32_t(v >> 32);
    }
    bool moves(State& s, const std::string& shape) const {
        const Operand &a = operands_[0], &b = operands_[1];
        if (shape == "rs") s.r[a.number] = s.s[b.number];
        else if (shape == "sr") s.s[a.number] = s.r[b.number];
        else if (shape == "rd") s.r[a.number] = s.s[2 * b.number + b.half];
        else if (shape == "dr") s.s[2 * a.number + a.half] = s.r[b.number];
        else if (shape == "rrd") { const uint64_t v = read(s, operands_[2]); s.r[a.number] = uint32_t(v); s.r[b.number] = uint32_t(v >> 32); }
        else if (shape == "drr") write(s, a, uint64_t(s.r[operands_[2].number]) << 32 | s.r[b.number]);
        else if (shape == "rrss") { s.r[a.number] = s.s[operands_[2].number]; s.r[b.number] = s.s[operands_[3].number]; }
        else if (shape == "ssrr") { s.s[a.number] = s.r[operands_[2].number]; s.s[b.number] = s.r[operands_[3].number]; }
        else return false;
        return true;
    }
    // One register, or as many as LEN says when the first operand is outside the first bank: the banks are four queues that go round.
    bool vector(State& s, Vfp& unit) const {
        const Format f = format(types_[0]);
        const uint32_t bank = f.bits == 64 ? 4 : 8, stride = (unit.fpscr >> 20 & 3) == 3 ? 2 : 1;
        const uint32_t length = operands_[0].number < bank ? 1 : (unit.fpscr >> 16 & 7) + 1;
        const bool scalar = operands_.back().number < bank;
        for (uint32_t step = 0; step < length; ++step) {
            std::vector<Operand> now = operands_;
            for (size_t k = 0; k < now.size(); ++k)
                if (k + 1 < now.size() || !scalar) now[k].number = now[k].number / bank * bank + (now[k].number + step * stride) % bank;
            const uint64_t d = read(s, now[0]), n = read(s, now[1]), m = read(s, now.back());
            uint64_t out = 0;
            if (name_ == "vmla") out = unit.mla(f, d, n, m);
            else if (name_ == "vmls") out = unit.mls(f, d, n, m);
            else if (name_ == "vnmla") out = unit.nmla(f, d, n, m);
            else if (name_ == "vnmls") out = unit.nmls(f, d, n, m);
            else if (name_ == "vmul") out = unit.mul(f, n, m);
            else if (name_ == "vnmul") out = unit.nmul(f, n, m);
            else if (name_ == "vadd") out = unit.add(f, n, m);
            else if (name_ == "vsub") out = unit.sub(f, n, m);
            else if (name_ == "vdiv") out = unit.div(f, n, m);
            else if (name_ == "vsqrt") out = unit.sqrt(f, m);
            else if (name_ == "vmov") out = m;
            else if (name_ == "vabs") out = m & ~sign_of(f);
            else if (name_ == "vneg") out = m ^ sign_of(f);
            else return false;
            write(s, now[0], out);
        }
        return true;
    }

    std::string name_, condition_;
    std::vector<std::string> types_;
    std::vector<Operand> operands_;
};

}  // namespace vfp_test
