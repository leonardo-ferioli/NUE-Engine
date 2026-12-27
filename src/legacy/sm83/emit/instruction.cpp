// The statements of one instruction: the table of emit.hpp, chosen by the fields of the opcode as the interpreter chooses (x = bits 7-6, y = 5-3, z = 2-0, p = 5-4, q = 3). The bytes of the instruction are not
// read again, so the time of reading them comes first, in one piece; from there on every access is at the machine cycle at which the processor does it, and that is all that a device can see.
#include "emit/emit.hpp"
#include "emit/emit_text.hpp"

namespace nue::legacy::sm83::recomp {
namespace {

const char* const kReg[] = {"c.b", "c.c", "c.d", "c.e", "c.h", "c.l", nullptr, "c.a"};
const char* const kPair[] = {"bc(c)", "de(c)", "hl(c)", "c.sp"};
const char* const kAlu[] = {"add", "adc", "sub", "sbc", "and_", "xor_", "or_", "cp"};
const char* const kRotate[] = {"rlc", "rrc", "rl", "rr", "sla", "sra", "swap", "srl"};
const char* const kOnA[] = {"ops::rotate_a<ops::rlc>(c);", "ops::rotate_a<ops::rrc>(c);", "ops::rotate_a<ops::rl>(c);", "ops::rotate_a<ops::rr>(c);", "ops::daa(c);", "ops::cpl(c);", "ops::scf(c);", "ops::ccf(c);"};

class Writer {
public:
    Writer(const Location& where, const isa::Instruction& i, const Inside& inside) : where_(where), i_(i), inside_(inside) {}
    std::string statements() const {
        const unsigned op = i_.opcode & 0xFF, x = op >> 6, y = op >> 3 & 7, z = op & 7;
        if (i_.opcode & 0x100) return prefixed(x, y, z);
        switch (x) {
            case 0: return low(y, z);
            case 1:
                if (op == 0x76) return "tick(c, 1); c.halted = 1; attention(c); " + leave(i_.next());
                if (z == 6) return print("tick(c, 1); %s = read(c, hl(c));", kReg[y]);
                if (y == 6) return print("tick(c, 1); write(c, hl(c), %s);", kReg[z]);
                return y == z ? "tick(c, 1);" : print("tick(c, 1); %s = %s;", kReg[y], kReg[z]);
            case 2: return print("tick(c, 1); ops::%s(c, %s);", kAlu[y], z == 6 ? "read(c, hl(c))" : kReg[z]);
            default: return high(y, z);
        }
    }

private:
    static std::string set_pair(unsigned p, const std::string& v) {
        static const char* const kSet[] = {"set_bc(c, ", "set_de(c, ", "set_hl(c, "};
        return p < 3 ? kSet[p] + v + ");" : "c.sp = uint16_t(" + v + ");";
    }
    static std::string leave(uint16_t to) { return print("SM83_LEAVE(0x%04X)", to); }
    // To an address that the instruction names.
    std::string go(uint16_t to) const {
        if (to >> 14 == where_.window && inside_.count({where_.window, where_.bank, to})) return print("goto L_%04X;", to);
        return leave(to);
    }
    std::string call(uint16_t to) const { return print("ops::push(c, 0x%04X); ", i_.next()) + leave(to); }
    static std::string back(const char* more = "") { return std::string("const uint16_t to = ops::pop(c); tick(c, 1); ") + more + "SM83_LEAVE(to)"; }
    static std::string when(unsigned before, unsigned condition, const std::string& then) { return print("tick(c, %u); if (ops::when<%u>(c)) { ", before, condition) + then + " }"; }

    std::string low(unsigned y, unsigned z) const {                                  // 00-3F
        const unsigned p = y >> 1, q = y & 1, n = i_.operand;
        switch (z) {
            case 0:
                if (y == 0) return "tick(c, 1);";
                if (y == 1) return print("tick(c, 3); write(c, 0x%04X, uint8_t(c.sp)); write(c, 0x%04X, uint8_t(c.sp >> 8));", n, (n + 1) & 0xFFFF);
                if (y == 2) return print("tick(c, 1); c.pc = 0x%04X; c.bus.stop(c); return;", i_.next());          // its cycles are the console's
                if (y == 3) return "tick(c, 3); " + go(i_.target());
                return when(2, y - 4, "tick(c, 1); " + go(i_.target()));
            case 1:
                if (q == 0) return "tick(c, 3); " + set_pair(p, print("0x%04X", n));
                return print("tick(c, 2); ops::add_hl(c, %s);", kPair[p]);
            case 2:
                if (p < 2) return print(q == 0 ? "tick(c, 1); write(c, %s, c.a);" : "tick(c, 1); c.a = read(c, %s);", kPair[p]);
                return print("tick(c, 1); const uint16_t at = hl(c); %s set_hl(c, at %c 1u);", q == 0 ? "write(c, at, c.a);" : "c.a = read(c, at);", p == 2 ? '+' : '-');
            case 3: return "tick(c, 2); " + set_pair(p, print("%s %c 1u", kPair[p], q == 0 ? '+' : '-'));
            case 4:
            case 5: {
                const char* const what = z == 4 ? "inc" : "dec";
                if (y == 6) return print("tick(c, 1); const uint8_t v = read(c, hl(c)); write(c, hl(c), ops::%s(c, v));", what);
                return print("tick(c, 1); %s = ops::%s(c, %s);", kReg[y], what, kReg[y]);
            }
            case 6: return y == 6 ? print("tick(c, 2); write(c, hl(c), 0x%02X);", n) : print("tick(c, 2); %s = 0x%02X;", kReg[y], n);
            default: return std::string("tick(c, 1); ") + kOnA[y];
        }
    }

    std::string high(unsigned y, unsigned z) const {                                 // C0-FF
        const unsigned p = y >> 1, q = y & 1, n = i_.operand;
        switch (z) {
            case 0:
                if (y < 4) return when(2, y, back());
                if (y == 4) return print("tick(c, 2); write(c, 0xFF%02X, c.a);", n);
                if (y == 5) return print("tick(c, 4); c.sp = ops::add_sp(c, 0x%02X);", n);
                if (y == 6) return print("tick(c, 2); c.a = read(c, 0xFF%02X);", n);
                return print("tick(c, 3); set_hl(c, ops::add_sp(c, 0x%02X));", n);
            case 1:
                if (q == 0) return "tick(c, 1); " + (p == 3 ? std::string("ops::set_af(c, ops::pop(c));") : set_pair(p, "ops::pop(c)"));
                if (p == 0) return "tick(c, 1); " + back();
                if (p == 1) return "tick(c, 1); " + back("c.ime = 1; attention(c); ");
                return p == 2 ? "tick(c, 1); SM83_LEAVE(hl(c))" : "tick(c, 2); c.sp = hl(c);";
            case 2:
                if (y < 4) return when(3, y, "tick(c, 1); " + go(i_.target()));
                if (y == 4) return "tick(c, 1); write(c, uint16_t(0xFF00 | c.c), c.a);";
                if (y == 5) return print("tick(c, 3); write(c, 0x%04X, c.a);", n);
                if (y == 6) return "tick(c, 1); c.a = read(c, uint16_t(0xFF00 | c.c));";
                return print("tick(c, 3); c.a = read(c, 0x%04X);", n);
            case 3:
                if (y == 0) return "tick(c, 4); " + go(i_.target());
                return y == 6 ? "tick(c, 1); c.ime = 0; c.ei_delay = 0;" : "tick(c, 1); c.ei_delay = 1; attention(c);";
            case 4: return when(3, y, "tick(c, 1); " + call(i_.target()));
            case 5:
                if (q == 1) return "tick(c, 4); " + call(i_.target());
                return print("tick(c, 2); ops::push(c, %s);", p == 3 ? "ops::af(c)" : kPair[p]);
            case 6: return print("tick(c, 2); ops::%s(c, 0x%02X);", kAlu[y], n);
            default: return "tick(c, 2); " + call(i_.target());                      // RST
        }
    }

    std::string prefixed(unsigned x, unsigned y, unsigned z) const {                 // after CB
        const std::string v = z == 6 ? "v" : kReg[z];
        if (x == 1) return z == 6 ? print("tick(c, 2); ops::bit(c, %u, read(c, hl(c)));", y) : print("tick(c, 2); ops::bit(c, %u, %s);", y, kReg[z]);
        std::string result;
        if (x == 0) result = print("ops::%s(c, %s)", kRotate[y], v.c_str());
        else if (x == 2) result = print("uint8_t(%s & 0x%02X)", v.c_str(), ~(1u << y) & 0xFF);
        else result = print("uint8_t(%s | 0x%02X)", v.c_str(), 1u << y);
        if (z == 6) return "tick(c, 2); const uint8_t v = read(c, hl(c)); write(c, hl(c), " + result + ");";
        return "tick(c, 2); " + v + " = " + result + ";";
    }

    const Location where_;
    const isa::Instruction& i_;
    const Inside& inside_;
};

}  // namespace

bool translated(const Location& where, const isa::Instruction& i) { return (i.flags & isa::kExists) && (where.address & 0x3FFFu) + i.length <= 0x4000; }

bool goes_on(const isa::Instruction& i) { return (i.flags & isa::kConditional) || !(i.flags & (isa::kJump | isa::kCall | isa::kReturn | isa::kStops)); }

std::string emit_instruction(const Location& where, const isa::Instruction& i, const Inside& inside) {
    if (!translated(where, i)) return print("{ SM83_LEAVE(0x%04X) }", where.address);
    return "{ " + Writer(where, i, inside).statements() + " }";
}

}  // namespace nue::legacy::sm83::recomp
