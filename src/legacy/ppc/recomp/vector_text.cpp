#include "recomp/vector_text.hpp"

#include <string_view>

namespace nue::legacy::ppc::tool {

void vector_call(Emitter& e, const std::string& function, const std::string& first) {
    const OpInfo& o = info(e.i.op);
    std::string numbers, values = first;
    for (size_t k = 1; k < 6 && o.operands[k] != Field::none; ++k) {
        const bool number = info(o.operands[k]).kind == Kind::Number;
        std::string& to = number ? numbers : values;
        if (!to.empty()) to += ", ";
        const int32_t n = e.i.operand(o.operands[k]);
        to += number ? fmt::format("{}", n) : e.v(uint32_t(n));
    }
    if (!numbers.empty()) numbers = "<" + numbers + ">";
    e.line("{} = ppc_{}{}({});", e.v(e.i.rd()), function, numbers, values);
}
void vector_call(Emitter& e) { vector_call(e, info(e.i.op).name); }
void vector_saturate(Emitter& e) { vector_call(e, info(e.i.op).name, shows_sat(e.unit) ? "ctx.vscr" : "kPpcNoSat"); }

void vector_compare(Emitter& e, const char* summary) {
    vector_call(e);
    if (e.i.record_vector()) e.line("{}.set({}({}));", e.cr(6), summary, e.v(e.i.rd()));
}

namespace {
// FPSCR was written after the last switch of the mode: the host now rounds as the scalar unit does.
bool fpscr_since(const std::string& text) {
    constexpr size_t kLookBack = 8192;                                  // as far as float.cpp looks for the switch
    const std::string_view tail = std::string_view(text).substr(text.size() > kLookBack ? text.size() - kLookBack : 0);
    const size_t at = tail.rfind("FlushMode");
    for (const char* writer : {"ppc_write_fpscr(", "ppc_set_fpscr_bit(", "ppc_take_fpscr_field("}) if (tail.find(writer, at == std::string_view::npos ? 0 : at) != std::string_view::npos) return true;
    return false;
}
}  // namespace

// vector_mode() decides whether a switch is due, and what it writes has to go: enableFlushMode() knows neither NJ nor the rounding mode.
void vector_unit(Emitter& e) {
    if (!e.cpu.altivec || e.options.skip_flush_mode) return;
    const size_t before = e.text.size();
    vector_mode(e);
    if (e.text.size() == before && !fpscr_since(e.text)) return;
    e.text.resize(before);
    e.line("ppc_vectorFlushMode(ctx.fpscr, ctx.vscr);");
}

// SAT stays until the guest looks, and only mfvscr looks. Reading a whole program takes a moment, so the answer is kept for the program with this hash.
bool shows_sat(const Unit& unit) {
    thread_local uint64_t known = 0;
    thread_local bool shows = false;
    if (unit.hash != 0 && unit.hash == known) return shows;
    known = unit.hash;
    shows = false;
    const OpInfo& o = info(Op::mfvscr);
    for (const Section& s : unit.program.sections) {
        if (!s.execute) continue;
        for (size_t at = 0; at + 4 <= s.bytes.size() && !shows; at += 4)
            shows = ((uint32_t(s.bytes[at]) << 24 | uint32_t(s.bytes[at + 1]) << 16 | uint32_t(s.bytes[at + 2]) << 8 | s.bytes[at + 3]) & o.mask) == o.pattern;
    }
    return shows;
}

}  // namespace nue::legacy::ppc::tool
