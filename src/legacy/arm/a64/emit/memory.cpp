// General registers with every addressing mode, and pairs of X. Vector registers, W pairs, ldpsw and the rest: the package arm-a64-integer.
#include "a64/emit/writer.hpp"

namespace nue::legacy::arm::tool::a64 {
namespace {

// opc and size of a single transfer: 0 store, 1 load, 2 load with sign to 64 bits, 3 load with sign to 32 bits.
void transfer(Writer& w, uint32_t size, uint32_t opc, uint32_t t, const std::string& address) {
    const uint32_t bits = 8u << size;
    if (opc == 0) { w.line("A64_STORE{}({}, {});", bits, address, w.x(t)); return; }
    const std::string v = fmt::format("A64_LOAD{}({})", bits, address);
    if (opc == 1) w.set(true, t, v);
    else if (opc == 2) w.set(true, t, fmt::format("uint64_t(int64_t(int{}_t({})))", bits, v));
    else w.set(false, t, fmt::format("uint32_t(int32_t(int{}_t({})))", bits, v));
}

}  // namespace

bool emit_memory(Writer& w, const Insn& i) {
    const uint32_t t = i.bits(4, 0), n = i.bits(9, 5), size = i.bits(31, 30), opc = i.bits(23, 22);
    const auto offset = [&](int64_t v) { return v ? fmt::format("c.x[{}] {} {}", n, v < 0 ? "-" : "+", v < 0 ? -v : v) : fmt::format("c.x[{}]", n); };
    switch (i.op()) {
        case A64Op::PRFM_imm: case A64Op::PRFM_unscaled_imm: case A64Op::PRFM_lit: return true;
        case A64Op::LDR_lit_gen: w.set(true, t, fmt::format("A64_LOAD{}({})", size ? 64 : 32, w.image_address(i.target()))); return true;
        case A64Op::LDRSW_lit: w.set(true, t, fmt::format("uint64_t(int64_t(int32_t(A64_LOAD32({}))))", w.image_address(i.target()))); return true;
        case A64Op::STRx_LDRx_imm_2:
            if (size == 3 && opc == 2) return true;                                             // prfm
            transfer(w, size, opc, t, offset(int64_t(i.bits(21, 10)) << size));
            return true;
        case A64Op::STURx_LDURx:
            if (size == 3 && opc == 2) return true;
            transfer(w, size, opc, t, offset(i.signed_bits(20, 12)));
            return true;
        case A64Op::STRx_LDRx_imm_1: {                                                          // before and after, with the base written
            const bool before = i.bits(11, 11);
            if (n == t && n != 31) return false;                                                // the base is the register that moves: compilers do not write it
            w.line("const uint64_t a = {};", before ? offset(i.signed_bits(20, 12)) : offset(0));
            transfer(w, size, opc, t, "a");
            w.line("c.x[{}] = {};", n, before ? "a" : offset(i.signed_bits(20, 12)));
            return true;
        }
        case A64Op::STRx_reg: case A64Op::LDRx_reg:
            if (size == 3 && opc == 2) return true;
            transfer(w, size, opc, t, fmt::format("c.x[{}] + {}", n, w.extended(i.bits(20, 16), i.bits(15, 13), i.bits(12, 12) ? size : 0)));
            return true;
        case A64Op::STP_LDP_gen: {
            const uint32_t mode = i.bits(24, 23), second = i.bits(14, 10);                      // 1 after, 2 offset, 3 before
            const bool load = i.bits(22, 22);
            if (size != 2 && size != 0) return false;
            const uint32_t bytes = size == 2 ? 8 : 4;
            const int64_t by = i.signed_bits(21, 15) * bytes;
            w.line("const uint64_t a = {};", mode == 1 ? offset(0) : offset(by));
            if (load) {
                w.line("const uint64_t first = A64_LOAD{0}(a), next = A64_LOAD{0}(a + {1});", bytes * 8, bytes);
                if (mode != 2) w.line("c.x[{}] = {};", n, mode == 3 ? "a" : offset(by));
                w.set(true, t, "first");
                w.set(true, second, "next");
            } else {
                w.line("A64_STORE{0}(a, {1}); A64_STORE{0}(a + {2}, {3});", bytes * 8, w.x(t), bytes, w.x(second));
                if (mode != 2) w.line("c.x[{}] = {};", n, mode == 3 ? "a" : offset(by));
            }
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64
