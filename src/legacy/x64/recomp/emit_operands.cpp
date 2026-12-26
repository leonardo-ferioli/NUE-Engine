// Emit: operands (emitter.h).
#include "output.h"

namespace nue::x64recomp {
namespace {

// A general register as the context has it: which of the sixteen, and whether it is one of ah ch dh bh.
struct General { unsigned index = 0; bool high = false; unsigned bits = 0; };
bool general(ZydisRegister r, General& out) {
    const ZydisRegister whole = ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LONG_64, r);
    if (whole < ZYDIS_REGISTER_RAX || whole > ZYDIS_REGISTER_R15) return false;
    out.index = whole - ZYDIS_REGISTER_RAX;
    out.high = r >= ZYDIS_REGISTER_AH && r <= ZYDIS_REGISTER_BH;
    out.bits = ZydisRegisterGetWidth(ZYDIS_MACHINE_MODE_LONG_64, r);
    return true;
}

// Through the stack pointer: the thread's own memory, which needs no ordering.
bool on_stack(const ZydisDecodedOperand& o) { return o.mem.base == ZYDIS_REGISTER_RSP && o.mem.segment != ZYDIS_REGISTER_FS && o.mem.segment != ZYDIS_REGISTER_GS; }

}  // namespace

std::string Emit::reg(ZydisRegister r) const {
    General g;
    if (!general(r, g)) return "/* not a general register */";
    if (g.bits == 64) return format("c.r[%u]", g.index);
    return g.high ? format("uint8_t(c.r[%u] >> 8)", g.index) : format("%s(c.r[%u])", type(g.bits), g.index);
}

void Emit::set_reg(ZydisRegister r, const std::string& value) {
    General g;
    if (!general(r, g)) { problem("a write to a register that is not general"); return; }
    if (g.bits == 64) line("c.r[%u] = %s;", g.index, value.c_str());
    else if (g.bits == 32) line("c.r[%u] = uint32_t(%s);", g.index, value.c_str());
    else line("x64_set%s(c.r[%u], %s(%s));", g.bits == 16 ? "16" : g.high ? "8h" : "8", g.index, type(g.bits), value.c_str());
}

std::string Emit::read(unsigned i, unsigned as_bits) const {
    const ZydisDecodedOperand& o = in.operands[i];
    const unsigned own = o.size, wanted = as_bits ? as_bits : own;
    if (o.type == ZYDIS_OPERAND_TYPE_IMMEDIATE) {
        const uint64_t mask = wanted >= 64 ? ~0ull : (1ull << wanted) - 1;
        return format("%s(0x%llxull)", type(wanted), static_cast<unsigned long long>(o.imm.value.u & mask));
    }
    std::string value;
    if (o.type == ZYDIS_OPERAND_TYPE_REGISTER) value = reg(o.reg.value);
    else if (o.type == ZYDIS_OPERAND_TYPE_MEMORY) value = format("%s(%s, %s)", on_stack(o) ? "X64_STACK_LOAD" : "X64_LOAD", type(own), address(i).c_str());
    else return "/* operand */";
    return wanted == own ? value : format("%s(%s)", type(wanted), value.c_str());
}

std::string Emit::read_signed(unsigned i, unsigned as_bits) const {
    const unsigned own = in.operands[i].size, wanted = as_bits ? as_bits : own;
    if (in.operands[i].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) return read(i, wanted);
    return format("%s(%s(%s(%s)))", type(wanted), type(wanted, true), type(own, true), read(i).c_str());
}

void Emit::write(unsigned i, const std::string& value) {
    const ZydisDecodedOperand& o = in.operands[i];
    if (o.type == ZYDIS_OPERAND_TYPE_REGISTER) set_reg(o.reg.value, value);
    else if (o.type == ZYDIS_OPERAND_TYPE_MEMORY) line("%s(%s, %s, %s);", on_stack(o) ? "X64_STACK_STORE" : "X64_STORE", type(o.size), address(i).c_str(), value.c_str());
    else problem("a write to an operand that is neither a register nor memory");
}

std::string Emit::image(uint64_t rva) const { return format("(%s_image + 0x%llx)", program.image.name.c_str(), static_cast<unsigned long long>(rva)); }

std::string Emit::address(unsigned i, bool segment) const {
    const ZydisDecodedOperand& o = in.operands[i];
    const auto& m = o.mem;
    std::string sum;
    const auto add = [&](const std::string& term) { sum += sum.empty() ? term : " + " + term; };
    if (m.base == ZYDIS_REGISTER_RIP || m.base == ZYDIS_REGISTER_EIP) add(image(target_of(in, i) == kNone ? in.next() + uint64_t(m.disp.value) : target_of(in, i)));
    else {
        if (m.base != ZYDIS_REGISTER_NONE) add(format("uint64_t(%s)", reg(m.base).c_str()));
        if (m.index != ZYDIS_REGISTER_NONE) add(m.scale > 1 ? format("uint64_t(%s) * %u", reg(m.index).c_str(), unsigned(m.scale)) : format("uint64_t(%s)", reg(m.index).c_str()));
        if (m.disp.value || sum.empty()) add(format("0x%llxull", static_cast<unsigned long long>(m.disp.value)));
    }
    if (in.info.address_width == 32) sum = "uint64_t(uint32_t(" + sum + "))";
    if (segment && m.segment == ZYDIS_REGISTER_FS) sum = "c.fs_base + " + sum;
    if (segment && m.segment == ZYDIS_REGISTER_GS) sum = "c.gs_base + " + sum;
    return "(" + sum + ")";
}

std::string Emit::vector(unsigned i, unsigned bytes, bool written, bool loaded) {
    const ZydisDecodedOperand& o = in.operands[i];
    if (o.type == ZYDIS_OPERAND_TYPE_REGISTER) return format("c.v[%u]", vector_index(i));
    const unsigned n = out_.temporaries++;
    const std::string name = format("m%u", n), where = format("a%u", n);
    line("const uint64_t %s = %s; V256 %s{};", where.c_str(), address(i).c_str(), name.c_str());
    if (loaded) line("x64_vload(%s, %s, %u);", name.c_str(), where.c_str(), bytes);
    if (written) written_.push_back({name, where, bytes});
    return name;
}

void Emit::vector_done() {
    for (const Written& w : written_) line("x64_vstore(%s, %s, %u);", w.address.c_str(), w.name.c_str(), w.bytes);
    written_.clear();
}

}  // namespace nue::x64recomp
