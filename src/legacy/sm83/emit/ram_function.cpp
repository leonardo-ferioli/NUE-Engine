// The text of a function that stands for code in memory. The statements are the ones of emit_instruction; what is different here: an operand that the program changes is read when the instruction runs, a write that may hit
// the function's own bytes is followed by a comparison, and a piece that can stand anywhere counts its places from c.pc.
#include "emit/emit_text.hpp"
#include "emit/ram.hpp"

namespace nue::legacy::sm83::recomp {
namespace {

const char* const kReg[] = {"c.b", "c.c", "c.d", "c.e", "c.h", "c.l", nullptr, "c.a"};
const char* const kAlu[] = {"add", "adc", "sub", "sbc", "and_", "xor_", "or_", "cp"};
const char* const kSetPair[] = {"set_bc(c, n);", "set_de(c, n);", "set_hl(c, n);", "c.sp = n;"};

// Where an instruction writes to memory, before it runs. bytes 0: it does not.
struct Write { std::string address; int number = -1; unsigned bytes = 0; };

class RamWriter {
public:
    RamWriter(const RamPiece& p, const std::string& block) : p_(p), block_(block) {
        for (const auto& [n, i] : p.code) inside_.insert(location(n));
    }

    std::string function(const std::string& name) const {
        std::string out = anywhere() ? print("// %zu bytes, wherever they stand", p_.bytes.size()) + (p_.from.empty() ? "" : ": a transfer to object memory, from " + p_.from) : print("// %04X to %04X", p_.address, unsigned(p_.address) + unsigned(p_.bytes.size()) - 1);
        out += print(", %zu instructions\nstatic void ", p_.code.size()) + name + "(Context& c) {\n";
        if (anywhere()) out += "    const uint16_t base = c.pc;\n    goto E_0000;\n";
        else {
            out += "    switch (c.pc) {";
            size_t n = 0;
            for (const auto& [at, i] : p_.code) out += (n++ % 6 == 0 ? "\n        " : " ") + print("case 0x%04X: goto E_%04X;", label(at), label(at));
            out += "\n        default: step(c); return;\n    }\n";
        }
        for (auto at = p_.code.begin(); at != p_.code.end(); ++at) {
            const auto after = std::next(at);
            const isa::Instruction& i = at->second;
            std::string line = print("E_%04X: ", label(at->first)) + statements(at->first, i);
            if (goes_on(i)) {
                const size_t next = size_t(at->first) + i.length;
                if (!p_.code.count(uint16_t(next))) line += " SM83_LEAVE(" + place(int(next)) + ")";
                else if (after == p_.code.end() || after->first != next) line += print(" goto L_%04X;", label(next));
            }
            if (line.size() < 100) line.resize(100, ' ');
            out += print("L_%04X: SM83_BOUNDARY(", label(at->first)) + place(at->first) + ")\n" + line + " // " + (changed(at->first, i) ? isa::text(i.opcode) : i.text()) + "\n";
        }
        return out + "}\n";
    }

private:
    bool anywhere() const { return p_.address == 0; }
    unsigned label(size_t n) const { return unsigned(p_.address + n) & 0xFFFF; }
    std::string place(int n) const { return anywhere() ? print("base %c %d", n < 0 ? '-' : '+', n < 0 ? -n : n) : print("0x%04X", label(size_t(n))); }
    Location location(size_t n) const { return {uint8_t(label(n) >> 14), 0, uint16_t(label(n))}; }
    bool changed(size_t n, const isa::Instruction& i) const {
        if (i.opcode & 0x100) return false;
        for (size_t k = 1; k < i.length; ++k) if (!p_.mask[n + k]) return true;
        return false;
    }

    // The value of the operand as it is in memory now.
    std::string operand(size_t n, const isa::Instruction& i) const {
        const auto byte = [&](size_t k) { return p_.mask[n + k] ? print("0x%02X", p_.bytes[n + k]) : "peek(c, uint16_t(" + place(int(n + k)) + "))"; };
        return i.length == 3 ? "uint16_t(" + byte(2) + " << 8 | " + byte(1) + ")" : byte(1);
    }

    // What emit_instruction writes, with `n` for the operand. The bytes of the instruction are read before anything else happens, so a CALL that pushes over them goes where they said.
    std::string with_operand(size_t at, const isa::Instruction& i) const {
        const unsigned op = i.opcode, y = op >> 3 & 7, p = y >> 1;
        const std::string next = place(int(at + i.length));
        const auto when = [&](unsigned before, const std::string& then) { return print("tick(c, %u); if (ops::when<%u>(c)) { tick(c, 1); ", before, y & 3) + then + " }"; };
        const std::string call = "ops::push(c, uint16_t(" + next + ")); SM83_LEAVE(n)", relative = "SM83_LEAVE(" + next + " + int8_t(n))";
        switch (op) {
            case 0x01: case 0x11: case 0x21: case 0x31: return std::string("tick(c, 3); ") + kSetPair[p];
            case 0x08: return "tick(c, 3); write(c, n, uint8_t(c.sp)); write(c, uint16_t(n + 1), uint8_t(c.sp >> 8));";
            case 0x18: return "tick(c, 3); " + relative;
            case 0x20: case 0x28: case 0x30: case 0x38: return when(2, relative);
            case 0x36: return "tick(c, 2); write(c, hl(c), uint8_t(n));";
            case 0xC3: return "tick(c, 4); SM83_LEAVE(n)";
            case 0xC2: case 0xCA: case 0xD2: case 0xDA: return when(3, "SM83_LEAVE(n)");
            case 0xCD: return "tick(c, 4); " + call;
            case 0xC4: case 0xCC: case 0xD4: case 0xDC: return when(3, call);
            case 0xE0: return "tick(c, 2); write(c, uint16_t(0xFF00 | n), c.a);";
            case 0xF0: return "tick(c, 2); c.a = read(c, uint16_t(0xFF00 | n));";
            case 0xE8: return "tick(c, 4); c.sp = ops::add_sp(c, uint8_t(n));";
            case 0xF8: return "tick(c, 3); set_hl(c, ops::add_sp(c, uint8_t(n)));";
            case 0xEA: return "tick(c, 3); write(c, n, c.a);";
            case 0xFA: return "tick(c, 3); c.a = read(c, n);";
            default: break;
        }
        if ((op & 0xC7) == 0x06) return print("tick(c, 2); %s = uint8_t(n);", kReg[y]);                     // LD r,n8
        if ((op & 0xC7) == 0xC6) return print("tick(c, 2); ops::%s(c, uint8_t(n));", kAlu[y]);              // ALU n8
        return {};                                                 // STOP, which does not look at its second byte
    }

    // In a piece that stands anywhere the only instruction with an address is a JR, whose target can be before the piece.
    std::string relative(size_t n, const isa::Instruction& i) const {
        const int to = int(n) + 2 + int8_t(uint8_t(i.operand));
        const std::string go = to >= 0 && p_.code.count(uint16_t(to)) ? print("goto L_%04X;", unsigned(to)) : "SM83_LEAVE(" + place(to) + ")";
        return print("{ tick(c, 2); if (ops::when<%u>(c)) { tick(c, 1); ", i.opcode >> 3 & 3u) + go + " } }";
    }

    Write writes(const isa::Instruction& i, bool changes) const {
        const unsigned op = i.opcode;
        if ((op & 0x1CF) == 0xC5) return {"uint16_t(c.sp - 2)", -1, 2};                                      // PUSH
        if (!(i.flags & isa::kWrites)) return {};                  // a CALL writes too, and leaves
        switch (op) {
            case 0x02: return {"bc(c)", -1, 1};
            case 0x12: return {"de(c)", -1, 1};
            case 0x08: return changes ? Write{"n", -1, 2} : Write{"", i.operand, 2};
            case 0xEA: return changes ? Write{"n", -1, 1} : Write{"", i.operand, 1};
            case 0xE0: return changes ? Write{"uint16_t(0xFF00 | n)", -1, 1} : Write{"", 0xFF00 | i.operand, 1};
            case 0xE2: return {"uint16_t(0xFF00 | c.c)", -1, 1};
            default: return {"hl(c)", -1, 1};
        }
    }

    // Whether a write to an address can change a byte of the piece. Work memory is there twice, and cartridge memory as often as it fits into its 8 KiB.
    unsigned length() const { return unsigned(p_.bytes.size()); }
    bool hits(unsigned address) const {
        address &= 0xFFFF;
        if (p_.address >= 0xA000 && p_.address < 0xC000) return address >= 0xA000 && address < 0xC000;
        if (p_.address >= 0xC000 && p_.address < 0xFE00) return ((address & 0xDFFF) - (p_.address & 0xDFFFu)) < length();
        return address - p_.address < length();
    }
    std::string hits(const std::string& address) const {
        if (p_.address >= 0xA000 && p_.address < 0xC000) return "(" + address + " & 0xE000) == 0xA000";
        if (p_.address >= 0xC000 && p_.address < 0xFE00) return print("uint16_t((%s & 0xDFFF) - 0x%04X) < %u", address.c_str(), p_.address & 0xDFFFu, length());
        return print("uint16_t(%s - 0x%04X) < %u", address.c_str(), p_.address, length());
    }

    std::string statements(size_t n, const isa::Instruction& i) const {
        const bool reads_operand = changed(n, i) && i.opcode != 0x10;
        const Write w = writes(i, reads_operand);
        std::string before, after;
        if (reads_operand) before = "const uint16_t n = " + operand(n, i) + "; ";
        const std::string compare = "SM83_STILL_THERE(" + block_ + ", " + place(0) + ", " + place(int(n + i.length)) + ")";
        if (w.bytes && w.number >= 0) {
            // LDH (46),A of a piece that stands anywhere: registers are no memory.
            if (anywhere() ? w.number < 0xFF00 || w.number >= 0xFF80 : hits(unsigned(w.number)) || (w.bytes == 2 && hits(unsigned(w.number) + 1))) after = " " + compare;
        } else if (w.bytes && anywhere()) after = " " + compare;
        else if (w.bytes) {
            before += "const uint16_t to = " + w.address + "; ";   // the instruction may change the register
            after = " if (" + hits(std::string("to")) + (w.bytes == 2 ? " || " + hits(std::string("(to + 1)")) : "") + ") { " + compare + " }";
        }
        std::string body = reads_operand ? with_operand(n, i) : anywhere() && (i.flags & isa::kRelative) ? relative(n, i) : emit_instruction(location(n), i, inside_);
        return before.empty() && after.empty() ? body : "{ " + before + body + after + " }";
    }

    const RamPiece& p_;
    const std::string block_;
    Inside inside_;
};

}  // namespace

std::string ram_function(const RamPiece& piece, const std::string& name, const std::string& block) { return RamWriter(piece, block).function(name); }

}  // namespace nue::legacy::sm83::recomp
