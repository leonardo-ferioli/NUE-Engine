// Quantised loads and stores: psq_l, psq_st and their forms. Owner: package ppc-paired. What the text calls is in include/nue_legacy/ppc/paired.h.
//
// A GQR says the type and the scale. Where the analysis has proved that nobody writes it (Unit::gqr_known) and static_gqr is on, its value is the one the system gave
// it, Options::gqr, and the text names type and scale: a load of two floats, or a conversion by a constant. Otherwise the code looks at the register each time.
// The forms with update write the address back as load_store.cpp does.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {
struct Form { bool store = false, update = false, indexed = false; };

bool find(Op op, Form& f) {
    switch (op) {
        case Op::psq_l: f = {false, false, false}; return true;
        case Op::psq_lu: f = {false, true, false}; return true;
        case Op::psq_lx: f = {false, false, true}; return true;
        case Op::psq_lux: f = {false, true, true}; return true;
        case Op::psq_st: f = {true, false, false}; return true;
        case Op::psq_stu: f = {true, true, false}; return true;
        case Op::psq_stx: f = {true, false, true}; return true;
        case Op::psq_stux: f = {true, true, true}; return true;
        default: return false;
    }
}

struct Format { const char* type = "float"; int bits = 32, scale = 0; };
Format format(uint32_t gqr_half) {                                      // the low half of a GQR is for stores, the high one for loads
    const int scale = int32_t(gqr_half << 18) >> 26;
    switch (gqr_half & 7) {
        case 4: return {"uint8_t", 8, scale};
        case 5: return {"uint16_t", 16, scale};
        case 6: return {"int8_t", 8, scale};
        case 7: return {"int16_t", 16, scale};
        default: return {};                                             // 0; and 1 to 3, which are invalid
    }
}

void load(Emitter& e, uint32_t w, uint32_t n, const std::string& at) {
    const std::string to = e.f(e.i.rd());
    if (e.options.static_gqr && e.unit.gqr_known[n]) {
        const Format f = format(e.options.gqr[n] >> 16);
        e.line("{} = PPC_PSQ_LOAD_AS({}, {}, {}, {});", to, f.type, f.scale, w, at);
    } else e.line("{} = PPC_PSQ_LOAD{}({}, ctx.gqr[{}], {});", to, n == 0 ? "_FLOAT" : "", w, n, at);
}
void store(Emitter& e, uint32_t w, uint32_t n, const std::string& at) {
    const std::string from = e.f(e.i.rd());
    const bool known = e.options.static_gqr && e.unit.gqr_known[n], pipe = e.unit.pipe_stores.contains(e.i.address);
    const Format f = format(e.options.gqr[n] & 0xFFFF);
    if (known && pipe) e.line("PPC_PIPE_U{}(PPC_PSQ_VALUE({}, {}, {}, {}));", w ? f.bits : 2 * f.bits, f.type, f.scale, w, from);
    else if (pipe) e.line("PPC_PSQ_PIPE({}, ctx.gqr[{}], {});", w, n, from);
    else if (known) e.line("PPC_PSQ_STORE_AS({}, {}, {}, 0x{:X}u, {}, {});", f.type, f.scale, w, e.options.gather_pipe, at, from);
    else e.line("PPC_PSQ_STORE{}({}, ctx.gqr[{}], 0x{:X}u, {}, {});", n == 0 ? "_FLOAT" : "", w, n, e.options.gather_pipe, at, from);
}
}  // namespace

bool emit_quantized(Emitter& e) {
    Form f;
    if (!find(e.i.op, f)) return false;
    const uint32_t w = uint32_t(e.i.operand(f.indexed ? Field::ps_WX : Field::ps_W)), n = uint32_t(e.i.operand(f.indexed ? Field::ps_IX : Field::ps_I));
    const auto access = [&](const std::string& at) { f.store ? store(e, w, n, at) : load(e, w, n, at); };
    if (f.update) {
        const std::string a = e.r(e.i.ra()), more = f.indexed ? e.r(e.i.rb()) + ".u32" : fmt::format("{}", e.i.ps_offset());
        e.line("{{ const uint32_t ea = {}.u32 + {};", a, more);
        access("ea");
        e.line("{}.u64 = ea; }}", a);
    } else access(f.indexed ? e.indexed() : e.address(e.i.ps_offset()));
    return true;
}

}  // namespace nue::legacy::ppc::tool
