// Loads and stores of several registers: lmw, stmw and the string instructions. Owner: package ppc-integer. Ported from src/legacy/x360/recomp/recompiler.cpp
// (docs/THIRD_PARTY_PPC.md), which has no lswx and stswx.
//
// Every register is named in the text, also where the number of bytes is known at run time only: a pass that keeps registers in locals sees each of them. The address
// is kept before the first load, because its register may be among those that are loaded.
#include "recomp/emitter.hpp"

#include <algorithm>

namespace nue::legacy::ppc::tool {
namespace {

std::string store(Emitter& e, int bits, const std::string& at, const std::string& value) {
    return e.unit.pipe_stores.contains(e.i.address) ? fmt::format("PPC_PIPE_U{}({});", bits, value) : fmt::format("PPC_STORE_U{}({}, {});", bits, at, value);
}
std::string offset(uint32_t bytes) { return bytes == 0 ? std::string("ea") : fmt::format("ea + {}", bytes); }

// The registers from rD to r31, one word each.
void multiple(Emitter& e, bool is_store) {
    e.line("{{ const uint32_t ea = {};", e.address());
    for (uint32_t n = e.i.rd(); n < 32; ++n) {
        const std::string at = offset((n - e.i.rd()) * 4);
        if (is_store) e.line("{}", store(e, 32, at, e.r(n) + ".u32"));
        else e.line("{}.u64 = PPC_LOAD_U32({});", e.r(n), at);
    }
    e.line("}}");
}

// NB bytes, 0 meaning 32, four to a register from its high end; after r31 comes r0. What a last register does not get is 0.
void string_immediate(Emitter& e, bool is_store) {
    const uint32_t bytes = e.i.rb() == 0 ? 32 : e.i.rb();
    e.line("{{ const uint32_t ea = {};", e.i.ra() == 0 ? std::string("0") : e.r(e.i.ra()) + ".u32");
    for (uint32_t at = 0; at < bytes; at += 4) {
        const std::string reg = e.r((e.i.rd() + at / 4) & 31);
        const uint32_t count = std::min(bytes - at, 4u);
        if (count == 4) {
            if (is_store) e.line("{}", store(e, 32, offset(at), reg + ".u32"));
            else e.line("{}.u64 = PPC_LOAD_U32({});", reg, offset(at));
            continue;
        }
        std::string value;
        for (uint32_t k = 0; k < count; ++k) {
            const uint32_t shift = 24 - 8 * k;
            if (is_store) e.line("{}", store(e, 8, offset(at + k), fmt::format("{}.u32 >> {}", reg, shift)));
            else value += fmt::format("{}uint32_t(PPC_LOAD_U8({})) << {}", k ? " | " : "", offset(at + k), shift);
        }
        if (!is_store) e.line("{}.u64 = {};", reg, value);
    }
    e.line("}}");
}

// XER says how many bytes, 0 to 127: up to 32 registers, all there are. With 0 nothing changes.
void string_indexed(Emitter& e, bool is_store) {
    e.line("{{ const uint32_t ea = {}, bytes = {}.count & 0x7Fu;", e.indexed(), e.xer());
    if (is_store) {
        e.line("const auto put = [&](uint32_t at, uint32_t v) {{");
        e.line("\tfor (uint32_t k = at; k < at + 4 && k < bytes; ++k, v <<= 8) {}", store(e, 8, "ea + k", "v >> 24"));
        e.line("}};");
    } else {
        e.line("const auto get = [&](uint32_t at) {{");
        e.line("\tuint32_t v = 0;");
        e.line("\tfor (uint32_t k = at; k < at + 4; ++k) v = v << 8 | (k < bytes ? PPC_LOAD_U8(ea + k) : 0u);");
        e.line("\treturn v;");
        e.line("}};");
    }
    for (uint32_t at = 0; at < 128; at += 4) {
        const std::string reg = e.r((e.i.rd() + at / 4) & 31);
        if (is_store) e.line("if (bytes > {}) put({}, {}.u32);", at, at, reg);
        else e.line("if (bytes > {}) {}.u64 = get({});", at, reg, at);
    }
    e.line("}}");
}
}  // namespace

bool emit_string(Emitter& e) {
    switch (e.i.op) {
        case Op::lmw: multiple(e, false); return true;
        case Op::stmw: multiple(e, true); return true;
        case Op::lswi: string_immediate(e, false); return true;
        case Op::stswi: string_immediate(e, true); return true;
        case Op::lswx: string_indexed(e, false); return true;
        case Op::stswx: string_indexed(e, true); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
