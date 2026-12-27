// Instructions as text, in the notation of the consoles' assemblers.
#include "nue_legacy/ps2/vu/decode.hpp"

#include <cstdio>

namespace nue::legacy::ps2::vu {

const char* name(Upper op) {
    switch (op) {
    case Upper::nop: return "nop";
    case Upper::add: return "add";
    case Upper::sub: return "sub";
    case Upper::mul: return "mul";
    case Upper::madd: return "madd";
    case Upper::msub: return "msub";
    case Upper::opmula: return "opmula";
    case Upper::opmsub: return "opmsub";
    case Upper::maximum: return "max";
    case Upper::minimum: return "mini";
    case Upper::absolute: return "abs";
    case Upper::to_int: return "ftoi";
    case Upper::from_int: return "itof";
    case Upper::clip: return "clip";
    case Upper::unknown: break;
    }
    return "unknown";
}

const char* name(Lower op) {
    static constexpr const char* names[] = {
        "nop", "loi", "lq", "sq", "lqi", "lqd", "sqi", "sqd", "ilw", "isw", "ilwr", "iswr", "iaddiu", "isubiu", "iaddi", "iadd", "isub", "iand", "ior",
        "fceq", "fcset", "fcand", "fcor", "fcget", "fseq", "fsset", "fsand", "fsor", "fmeq", "fmand", "fmor",
        "b", "bal", "jr", "jalr", "ibeq", "ibne", "ibltz", "ibgtz", "iblez", "ibgez", "move", "mr32", "mtir", "mfir", "rnext", "rget", "rinit", "rxor",
        "div", "sqrt", "rsqrt", "waitq", "xitop", "xtop", "xgkick", "mfp", "waitp", "esadd", "ersadd", "eleng", "erleng", "eatanxy", "eatanxz", "esum", "esqrt", "ersqrt", "ercpr", "esin", "eatan", "eexp",
        "unknown",
    };
    static_assert(sizeof names / sizeof names[0] == size_t(Lower::unknown) + 1);
    return names[size_t(op)];
}

namespace {

constexpr const char* kLanes[16] = {"", ".w", ".z", ".zw", ".y", ".yw", ".yz", ".yzw", ".x", ".xw", ".xz", ".xzw", ".xy", ".xyw", ".xyz", ".xyzw"};
constexpr const char kLane[] = "xyzw";

std::string vf(unsigned n) { return "vf" + std::to_string(n); }
std::string vf(unsigned n, unsigned lane) { return vf(n) + kLane[lane & 3]; }
std::string vi(unsigned n) { return "vi" + std::to_string(n); }
std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%X", v);
    return text;
}

std::string upper_text(const Instruction& i) {
    std::string s = name(i.upper);
    if (i.upper == Upper::nop) return s;
    if (i.upper == Upper::unknown) return s + " " + hex(i.upper_word);
    if (i.upper == Upper::clip) return s + " " + vf(i.fs) + ", " + vf(i.ft, 3);
    if (i.upper == Upper::to_int || i.upper == Upper::from_int) s += std::to_string(i.places);
    const bool cross = i.upper == Upper::opmula || i.upper == Upper::opmsub;
    if (i.to_acc && !cross) s += 'a';
    if (i.operand == Operand::lane) s += kLane[i.lane & 3];
    else if (i.operand != Operand::vector) s += i.operand == Operand::q ? 'q' : 'i';
    s += kLanes[i.dest & 15];
    s += i.to_acc ? " ACC" : " " + vf(i.fd);
    s += ", " + vf(i.fs);
    switch (i.upper) {
    case Upper::absolute: case Upper::to_int: case Upper::from_int: return s;
    default: break;
    }
    if (i.operand == Operand::vector) return s + ", " + vf(i.ft);
    if (i.operand == Operand::lane) return s + ", " + vf(i.ft, i.lane);
    return s + (i.operand == Operand::q ? ", Q" : ", I");
}

std::string lower_text(const Instruction& i, uint32_t address) {
    const std::string s = name(i.lower), lanes = kLanes[i.lower_dest & 15], n = std::to_string(i.immediate);
    const auto target = [&] { return hex((address + 8 + uint32_t(i.immediate) * 8) & 0xFFFF); };
    switch (i.lower) {
    case Lower::unknown: case Lower::load_i: return s + " " + hex(i.lower_word);
    case Lower::nop: case Lower::waitq: case Lower::waitp: return s;
    case Lower::lq: return s + lanes + " " + vf(i.lt) + ", " + n + "(" + vi(i.ls) + ")";
    case Lower::sq: return s + lanes + " " + vf(i.ls) + ", " + n + "(" + vi(i.lt) + ")";
    case Lower::lqi: return s + lanes + " " + vf(i.lt) + ", (" + vi(i.ls) + "++)";
    case Lower::lqd: return s + lanes + " " + vf(i.lt) + ", (--" + vi(i.ls) + ")";
    case Lower::sqi: return s + lanes + " " + vf(i.ls) + ", (" + vi(i.lt) + "++)";
    case Lower::sqd: return s + lanes + " " + vf(i.ls) + ", (--" + vi(i.lt) + ")";
    case Lower::ilw: case Lower::isw: return s + lanes + " " + vi(i.lt) + ", " + n + "(" + vi(i.ls) + ")";
    case Lower::ilwr: case Lower::iswr: return s + lanes + " " + vi(i.lt) + ", (" + vi(i.ls) + ")";
    case Lower::iaddiu: case Lower::isubiu: case Lower::iaddi: return s + " " + vi(i.lt) + ", " + vi(i.ls) + ", " + n;
    case Lower::iadd: case Lower::isub: case Lower::iand: case Lower::ior: return s + " " + vi(i.ld) + ", " + vi(i.ls) + ", " + vi(i.lt);
    case Lower::fceq: case Lower::fcand: case Lower::fcor: return s + " vi1, " + hex(uint32_t(i.immediate));
    case Lower::fcset: case Lower::fsset: return s + " " + hex(uint32_t(i.immediate));
    case Lower::fseq: case Lower::fsand: case Lower::fsor: return s + " " + vi(i.lt) + ", " + hex(uint32_t(i.immediate));
    case Lower::fmeq: case Lower::fmand: case Lower::fmor: return s + " " + vi(i.lt) + ", " + vi(i.ls);
    case Lower::fcget: case Lower::xtop: case Lower::xitop: return s + " " + vi(i.lt);
    case Lower::b: return s + " " + target();
    case Lower::bal: return s + " " + vi(i.lt) + ", " + target();
    case Lower::jr: case Lower::xgkick: return s + " " + vi(i.ls);
    case Lower::jalr: return s + " " + vi(i.lt) + ", " + vi(i.ls);
    case Lower::ibeq: case Lower::ibne: return s + " " + vi(i.lt) + ", " + vi(i.ls) + ", " + target();
    case Lower::ibltz: case Lower::ibgtz: case Lower::iblez: case Lower::ibgez: return s + " " + vi(i.ls) + ", " + target();
    case Lower::move: case Lower::mr32: return s + lanes + " " + vf(i.lt) + ", " + vf(i.ls);
    case Lower::mtir: return s + " " + vi(i.lt) + ", " + vf(i.ls, i.fsf);
    case Lower::mfir: return s + lanes + " " + vf(i.lt) + ", " + vi(i.ls);
    case Lower::rnext: case Lower::rget: return s + lanes + " " + vf(i.lt) + ", R";
    case Lower::rinit: case Lower::rxor: return s + " R, " + vf(i.ls, i.fsf);
    case Lower::div: case Lower::rsqrt: return s + " Q, " + vf(i.ls, i.fsf) + ", " + vf(i.lt, i.ftf);
    case Lower::sqrt: return s + " Q, " + vf(i.lt, i.ftf);
    case Lower::mfp: return s + lanes + " " + vf(i.lt) + ", P";
    case Lower::esadd: case Lower::ersadd: case Lower::eleng: case Lower::erleng: case Lower::eatanxy: case Lower::eatanxz: case Lower::esum: return s + " P, " + vf(i.ls);
    default: return s + " P, " + vf(i.ls, i.fsf);                 // the elementary functions of one number
    }
}

}  // namespace

std::string text(const Instruction& i, uint32_t address) {
    std::string bits;
    if (i.end) bits += "[E] ";
    if (i.release) bits += "[M] ";
    if (i.debug) bits += "[D] ";
    if (i.halt) bits += "[T] ";
    return bits + upper_text(i) + " | " + lower_text(i, address);
}

}  // namespace nue::legacy::ps2::vu
