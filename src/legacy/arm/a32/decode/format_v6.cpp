// The text of what the ARM11 has more: the ARMv6 and VFPv2. The fields are the ones that instr.hpp describes.
#include "a32/decode/format.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

std::string r(int n) { return text_register(n); }
std::string v(int n, bool wide) { return fmt::format("{}{}", wide ? 'd' : 's', n); }
const char* mode(const Instr& i) { return i.add ? (i.pre ? "ib" : "ia") : i.pre ? "db" : "da"; }

bool text_media(const Instr& i, Text& t) {
    const std::string turned = i.rotate ? fmt::format(", ror #{}", i.rotate) : "";
    const std::string added = i.rn >= 0 ? ", " + r(i.rn) : "";
    switch (i.op) {
        case Op::Sxtb: case Op::Sxtb16: case Op::Sxth: case Op::Uxtb: case Op::Uxtb16: case Op::Uxth:
            if (i.rn >= 0) t.name.insert(3, "a");                       // sxtab
            t.operands = r(i.rd) + added + ", " + r(i.rm) + turned;
            return true;
        case Op::Rev: case Op::Rev16: case Op::Revsh: t.operands = r(i.rd) + ", " + r(i.rm); return true;
        case Op::Pkhbt: case Op::Pkhtb: t.operands = r(i.rd) + added + ", " + r(i.rm) + text_shift(i); return true;
        case Op::Ssat: case Op::Usat: case Op::Ssat16: case Op::Usat16: t.operands = fmt::format("{}, #{}, {}{}", r(i.rd), i.bits, r(i.rm), text_shift(i)); return true;
        case Op::Sel: t.operands = r(i.rd) + added + ", " + r(i.rm); return true;
        case Op::Usad8:
            if (i.rn >= 0) t.name = "usada8";
            t.operands = r(i.rd) + ", " + r(i.rm) + ", " + r(i.rs) + added;
            return true;
        case Op::Smlad: case Op::Smlsd:
            if (i.rn < 0) t.name = i.op == Op::Smlad ? "smuad" : "smusd";
            if (i.x) t.name += "x";
            t.operands = r(i.rd) + ", " + r(i.rm) + ", " + r(i.rs) + added;
            return true;
        case Op::Smlald: case Op::Smlsld: case Op::Umaal:
            if (i.x) t.name += "x";
            t.operands = r(i.rd) + ", " + r(i.rd2) + ", " + r(i.rm) + ", " + r(i.rs);
            return true;
        case Op::Smmla: case Op::Smmls:
            if (i.rn < 0) t.name = "smmul";
            if (i.round) t.name += "r";
            t.operands = r(i.rd) + ", " + r(i.rm) + ", " + r(i.rs) + added;
            return true;
        case Op::ParallelAdd16: case Op::ParallelAsx: case Op::ParallelSax: case Op::ParallelSub16: case Op::ParallelAdd8: case Op::ParallelSub8: {
            static constexpr const char* kKinds[] = {"s", "q", "sh", "u", "uq", "uh"};
            t.name.insert(0, kKinds[size_t(i.parallel)]);
            t.operands = r(i.rd) + added + ", " + r(i.rm);
            return true;
        }
        default: return false;
    }
}
bool text_system(const Instr& i, Text& t) {
    switch (i.op) {
        case Op::Ldrex: case Op::Ldrexb: case Op::Ldrexh: t.operands = fmt::format("{}, [{}]", r(i.rd), r(i.rn)); return true;
        case Op::Ldrexd: t.operands = fmt::format("{}, {}, [{}]", r(i.rd), r(i.rd2), r(i.rn)); return true;
        case Op::Strex: case Op::Strexb: case Op::Strexh: t.operands = fmt::format("{}, {}, [{}]", r(i.rd), r(i.rm), r(i.rn)); return true;
        case Op::Strexd: t.operands = fmt::format("{}, {}, {}, [{}]", r(i.rd), r(i.rm), r(i.rm + 1), r(i.rn)); return true;
        case Op::Clrex: case Op::Yield: case Op::Wfe: case Op::Wfi: case Op::Sev: return true;
        case Op::Cps: {
            if (i.op1 & 2) t.name += i.op1 & 1 ? "id" : "ie";
            std::string bits;
            for (const uint32_t bit : {2u, 1u, 0u}) if (i.fields >> bit & 1) bits += "fia"[bit];
            if (i.has_imm) bits += (bits.empty() ? "" : ", ") + text_number(i.imm);
            t.operands = bits;
            return true;
        }
        case Op::Setend: t.operands = i.imm ? "be" : "le"; return true;
        case Op::Srs: case Op::Rfe:
            t.name += mode(i);
            t.operands = r(i.rn) + (i.writeback ? "!" : "") + (i.op == Op::Srs ? ", " + text_number(i.imm) : "");
            return true;
        default: return false;
    }
}
bool text_vfp(const Instr& i, Text& t) {
    const char* const type = i.wide ? ".f64" : ".f32";
    switch (i.op) {
        case Op::Vmla: case Op::Vmls: case Op::Vnmla: case Op::Vnmls: case Op::Vmul: case Op::Vnmul: case Op::Vadd: case Op::Vsub: case Op::Vdiv:
            t.type = type;
            t.operands = v(i.vd, i.wide) + ", " + v(i.vn, i.wide) + ", " + v(i.vm, i.wide);
            return true;
        case Op::Vmov: case Op::Vabs: case Op::Vneg: case Op::Vsqrt:
            t.type = type;
            t.operands = v(i.vd, i.wide) + ", " + v(i.vm, i.wide);
            return true;
        case Op::Vcmp: case Op::Vcmpe:
            t.type = type;
            t.operands = v(i.vd, i.wide) + ", " + (i.vm < 0 ? "#0" : v(i.vm, i.wide));
            return true;
        case Op::VcvtFloat:
            t.name = "vcvt";
            t.type = i.wide ? ".f32.f64" : ".f64.f32";
            t.operands = v(i.vd, !i.wide) + ", " + v(i.vm, i.wide);
            return true;
        case Op::VcvtFromInt:
            t.name = "vcvt";
            t.type = std::string(type) + (i.x ? ".s32" : ".u32");
            t.operands = v(i.vd, i.wide) + ", " + v(i.vm, false);
            return true;
        case Op::VcvtToInt:
            t.name = i.round ? "vcvtr" : "vcvt";
            t.type = std::string(i.x ? ".s32" : ".u32") + type;
            t.operands = v(i.vd, false) + ", " + v(i.vm, i.wide);
            return true;
        case Op::VmovToCore: case Op::VmovFromCore: {
            t.name = "vmov";
            if (i.wide) t.type = ".32";
            const std::string half = v(i.vn, i.wide) + (i.wide ? (i.x ? "[1]" : "[0]") : "");
            t.operands = i.op == Op::VmovToCore ? r(i.rd) + ", " + half : half + ", " + r(i.rd);
            return true;
        }
        case Op::VmovPairToCore: case Op::VmovPairFromCore: {
            t.name = "vmov";
            const std::string core = r(i.rd) + ", " + r(i.rd2), other = i.wide ? v(i.vm, true) : v(i.vm, false) + ", " + v(i.vm + 1, false);
            t.operands = i.op == Op::VmovPairToCore ? core + ", " + other : other + ", " + core;
            return true;
        }
        case Op::Vmsr: t.operands = "fpscr, " + r(i.rd); return true;
        case Op::Vmrs: t.operands = (i.rd == 15 ? "apsr_nzcv" : r(i.rd)) + ", fpscr"; return true;
        case Op::Vldr: case Op::Vstr: t.operands = v(i.vd, i.wide) + ", " + text_address(i); return true;
        case Op::Vldm: case Op::Vstm: {
            const bool load = i.op == Op::Vldm, x = i.imm > uint32_t(i.count) * (i.wide ? 8 : 4);                  // the form of the first VFP, with a word nobody reads
            const std::string list = i.count > 1 ? fmt::format("{{{}-{}}}", v(i.vd, i.wide), v(i.vd + i.count - 1, i.wide)) : fmt::format("{{{}}}", v(i.vd, i.wide));
            if (i.rn == 13 && i.writeback && i.pre != load && i.add == load && !x) { t.name = load ? "vpop" : "vpush"; t.operands = list; return true; }
            if (x) t.name = load ? "fldm" : "fstm";
            t.name += mode(i);
            if (x) t.name += "x";
            t.operands = r(i.rn) + (i.writeback ? "!, " : ", ") + list;
            return true;
        }
        default: return false;
    }
}

}  // namespace

bool text_v6(const Instr& i, Text& t) { return text_media(i, t) || text_system(i, t) || text_vfp(i, t); }

}  // namespace nue::legacy::arm::tool::a32
