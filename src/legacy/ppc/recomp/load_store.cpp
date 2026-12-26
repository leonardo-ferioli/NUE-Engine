// Owner: package ppc-integer. The form with update keeps the address before it writes the register, because both may be the same.
#include "recomp/emitter.hpp"

namespace nue::legacy::ppc::tool {
namespace {
struct Access { const char* type; int bits; bool store, update, indexed; };
}  // namespace

bool emit_load_store(Emitter& e) {
    const Insn& i = e.i;
    Access a;
    switch (i.op) {
        case Op::lbz: a = {"u", 8, false, false, false}; break;
        case Op::lbzu: a = {"u", 8, false, true, false}; break;
        case Op::lbzx: a = {"u", 8, false, false, true}; break;
        case Op::lwz: a = {"u", 32, false, false, false}; break;
        case Op::lwzu: a = {"u", 32, false, true, false}; break;
        case Op::lwzx: a = {"u", 32, false, false, true}; break;
        case Op::stb: a = {"u", 8, true, false, false}; break;
        case Op::stw: a = {"u", 32, true, false, false}; break;
        case Op::stwu: a = {"u", 32, true, true, false}; break;
        case Op::stwx: a = {"u", 32, true, false, true}; break;
        default: return false;
    }
    const std::string address = a.indexed ? e.indexed() : e.address(i.simm());
    if (a.update) e.line("{{ const uint32_t ea = {};", address);
    const std::string at = a.update ? "ea" : address;
    if (a.store) e.line("PPC_STORE_U{}({}, {}.u{});", a.bits, at, e.r(i.rd()), a.bits);
    else e.line("{}.u64 = PPC_LOAD_U{}({});", e.r(i.rd()), a.bits, at);
    if (a.update) e.line("{}.u64 = ea; }}", e.r(i.ra()));
    return true;
}

}  // namespace nue::legacy::ppc::tool
