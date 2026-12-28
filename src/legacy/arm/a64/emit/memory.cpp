// Loads and stores of general registers and, as plain moves of bytes, of vector registers. A load of B to D clears the rest of the vector register. What the processor
// leaves open is refused by name: a base register that is written back and also moves, and a pair loaded into one register. Compilers write neither.
#include "a64/emit/writer.hpp"

namespace nue::legacy::arm::tool::a64 {
namespace {

// opc and size of a single transfer: 0 store, 1 load, 2 load with sign to 64 bits, 3 load with sign to 32 bits.
void transfer(Writer& w, uint32_t size, uint32_t opc, uint32_t t, const Address& a) {
    const uint32_t bits = 8u << size;
    if (opc == 0) { w.line("A64_STORE{}({}, {});", bits, a.text, w.x(t)); return; }
    if (uint64_t v[2]; w.constant(a, 1u << size, v)) {
        const uint64_t sign = opc == 1 ? v[0] : uint64_t(int64_t(v[0] << (64 - bits)) >> (64 - bits));
        w.set(opc != 3, t, Known{Known::Number, sign});
        return;
    }
    const std::string v = fmt::format("A64_LOAD{}({})", bits, a.text);
    if (opc == 1) w.set(true, t, v);
    else if (opc == 2) w.set(true, t, fmt::format("uint64_t(int64_t(int{}_t({})))", bits, v));
    else w.set(false, t, fmt::format("uint32_t(int32_t(int{}_t({})))", bits, v));
}
// 1, 2, 4, 8 or 16 bytes of a vector register.
void vector_transfer(Writer& w, uint32_t bytes, bool load, uint32_t t, const Address& a) {
    if (!load) w.line("A64_STORE{}({}, c.v[{}]);", bytes * 8, a.text, t);
    else if (uint64_t v[2]; !w.constant(a, bytes, v)) w.line("c.v[{}] = A64_LOAD{}({});", t, bytes * 8, a.text);
    else if (v[1]) w.line("c.v[{}] = a64_pair(uint64_t(0x{:X}ull), uint64_t(0x{:X}ull));", t, v[0], v[1]);
    else w.line("c.v[{}] = 0x{:X}ull;", t, v[0]);
}
uint32_t vector_bytes(const Insn& i) { return i.bits(23, 23) ? 16 : 1u << i.bits(31, 30); }        // of the single transfers

// The base register plus a register that is extended and shifted.
Address indexed(const Writer& w, const Insn& i, uint32_t scale) {
    const uint32_t n = i.bits(9, 5), m = i.bits(20, 16), option = i.bits(15, 13), shift = i.bits(12, 12) ? scale : 0;
    if (const Known index = w.value(m); option == 3 && index.kind == Known::Number) return w.address(n, int64_t(index.value << shift));
    const Address base = w.address(n, 0);
    return {fmt::format("{} + {}", base.text, w.extended(m, option, shift))};
}

// Before (the address with the offset is used, and kept) and after (the base is used, and moves on): `use` gets the address.
template <class Use> void with_base(Writer& w, uint32_t n, int64_t by, bool before, Use use) {
    const Known moved = Writer::sum(w.known[n], {Known::Number, uint64_t(by)}, false);
    if (moved.kind != Known::Nothing) {
        use(w.address(n, before ? by : 0));
        w.set_sp(true, n, moved);
        return;
    }
    w.line("const uint64_t a = {};", w.address(n, before ? by : 0).text);
    use(Address{"a"});
    w.set_sp(true, n, before ? "a" : fmt::format("a {} {}", by < 0 ? "-" : "+", by < 0 ? -by : by));
}
Address next(const Address& a, uint32_t bytes, const Writer& w) {
    return a.place != kNoTarget ? w.address_of(a.place + bytes) : Address{fmt::format("{} + {}", a.text, bytes)};
}

void pair(Writer& w, const Insn& i, bool vector, uint32_t mode, uint32_t bytes, bool sign) {
    const uint32_t t = i.bits(4, 0), n = i.bits(9, 5), second = i.bits(14, 10);
    const bool load = i.bits(22, 22);
    const int64_t by = i.signed_bits(21, 15) * bytes;
    if (load && t == second) { w.refuse(i, "both halves of the pair go to one register"); return; }
    if ((mode & 1) && !vector && n != 31 && (n == t || n == second)) { w.refuse(i, "the base is written back and is one of the registers that move"); return; }
    const auto move = [&](const Address& a) {
        const Address b = next(a, bytes, w);
        if (vector) {
            vector_transfer(w, bytes, load, t, a);
            vector_transfer(w, bytes, load, second, b);
        } else if (load && t == n && a.place == kNoTarget) {                                     // the second address goes first
            w.line("const uint64_t first = A64_LOAD{}({});", bytes * 8, a.text);
            transfer(w, bytes == 8 ? 3 : 2, sign ? 2 : 1, second, b);
            w.set(true, t, sign ? "uint64_t(int64_t(int32_t(first)))" : "first");
        } else {
            transfer(w, bytes == 8 ? 3 : 2, !load ? 0 : sign ? 2 : 1, t, a);
            transfer(w, bytes == 8 ? 3 : 2, !load ? 0 : sign ? 2 : 1, second, b);
        }
    };
    if (mode & 1) with_base(w, n, by, mode == 3, move);
    else move(w.address(n, by));
}

}  // namespace

bool emit_memory(Writer& w, const Insn& i) {
    const uint32_t t = i.bits(4, 0), n = i.bits(9, 5), size = i.bits(31, 30), opc = i.bits(23, 22);
    const bool hint = size == 3 && opc == 2;                                                     // prfm: nothing
    switch (i.op()) {
        case A64Op::PRFM_imm: case A64Op::PRFM_unscaled_imm: case A64Op::PRFM_lit: return true;

        // ---- general registers
        case A64Op::LDR_lit_gen: transfer(w, size ? 3 : 2, 1, t, w.address_of(i.target())); return true;
        case A64Op::LDRSW_lit: transfer(w, 2, 2, t, w.address_of(i.target())); return true;
        case A64Op::STRx_LDRx_imm_2: if (!hint) transfer(w, size, opc, t, w.address(n, int64_t(i.bits(21, 10)) << size)); return true;
        case A64Op::STURx_LDURx: case A64Op::STTRB: case A64Op::LDTRB: case A64Op::LDTRSB: case A64Op::STTRH: case A64Op::LDTRH: case A64Op::LDTRSH: case A64Op::STTR: case A64Op::LDTR:
        case A64Op::LDTRSW:                                                                       // ldtr and sttr: with the rights of a program, which this one has
            if (!hint) transfer(w, size, opc, t, w.address(n, i.signed_bits(20, 12)));
            return true;
        case A64Op::STRx_LDRx_imm_1:
            if (n == t && n != 31) w.refuse(i, "the base is written back and is the register that moves");
            else with_base(w, n, i.signed_bits(20, 12), i.bits(11, 11), [&](const Address& a) { transfer(w, size, opc, t, a); });
            return true;
        case A64Op::STRx_reg: case A64Op::LDRx_reg: if (!hint) transfer(w, size, opc, t, indexed(w, i, size)); return true;
        case A64Op::STP_LDP_gen: pair(w, i, false, i.bits(24, 23), size == 2 ? 8 : 4, size == 1); return true;
        case A64Op::STNP_LDNP_gen: pair(w, i, false, 2, size == 2 ? 8 : 4, false); return true;    // the hint that nobody else needs the bytes soon is ignored

        // ---- vector registers
        case A64Op::LDR_lit_fpsimd: vector_transfer(w, 4u << size, true, t, w.address_of(i.target())); return true;
        case A64Op::STUR_fpsimd: case A64Op::LDUR_fpsimd: vector_transfer(w, vector_bytes(i), i.bits(22, 22), t, w.address(n, i.signed_bits(20, 12))); return true;
        case A64Op::STR_imm_fpsimd_2: case A64Op::LDR_imm_fpsimd_2: vector_transfer(w, vector_bytes(i), i.bits(22, 22), t, w.address(n, int64_t(i.bits(21, 10)) * vector_bytes(i))); return true;
        case A64Op::STR_imm_fpsimd_1: case A64Op::LDR_imm_fpsimd_1:
            with_base(w, n, i.signed_bits(20, 12), i.bits(11, 11), [&](const Address& a) { vector_transfer(w, vector_bytes(i), i.bits(22, 22), t, a); });
            return true;
        case A64Op::STR_reg_fpsimd: case A64Op::LDR_reg_fpsimd: vector_transfer(w, vector_bytes(i), i.bits(22, 22), t, indexed(w, i, i.bits(23, 23) ? 4 : size)); return true;
        case A64Op::STP_LDP_fpsimd: pair(w, i, true, i.bits(24, 23), 4u << size, false); return true;
        case A64Op::STNP_LDNP_fpsimd: pair(w, i, true, 2, 4u << size, false); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
