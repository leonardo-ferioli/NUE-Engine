// Vector loads and stores, and the counts for vperm that they need. Owner: package ppc-altivec. The macros are in include/nue_legacy/ppc/altivec/memory.h; the forms
// that end in l only tell the cache that the block will not be needed soon.
#include "recomp/vector_pairs.hpp"

namespace nue::legacy::ppc::tool {
namespace {

void load(Emitter& e, const std::string& access) { e.line("{} = {}{});", e.v(e.i.rd()), access, e.indexed()); }
void store(Emitter& e, const std::string& access) { e.line("{}{}, {});", access, e.indexed(), e.v(e.i.rd())); }

void load_part(Emitter& e, const char* side) { load(e, fmt::format("PPC_GUEST_VL{}X{}(", side, part_of_load(e) ? "_JOINED" : "")); }

void store_part(Emitter& e, const char* side) {
    uint32_t other = 0;
    switch (part_of_store(e, other)) {
        case StorePart::Alone: store(e, fmt::format("PPC_GUEST_VST{}X(", side)); break;
        case StorePart::First: break;                                   // the second one stores both
        case StorePart::Second: {
            const bool left = side[0] == 'L';
            const std::string here = e.indexed(), there = address_of(e, other);
            e.line("PPC_GUEST_VSTORE_JOINED({}, {}, {});", left ? here : there, left ? there : here, e.v(e.i.rd()));
            break;
        }
    }
}
}  // namespace

bool emit_joined_load(Emitter& e) {
    VectorPair pair;
    if (!joined_load(e, e.i.address, pair)) return false;
    e.line("{} = PPC_GUEST_VJOIN({}, {}, {}, {});", e.v(e.i.rd()), address_of(e, pair.left), address_of(e, pair.right), e.v(e.i.ra()), e.v(e.i.rb()));
    return true;
}

bool emit_vector_memory(Emitter& e) {
    switch (e.i.op) {
        case Op::lvx: case Op::lvxl: load(e, "PPC_GUEST_VLX("); return true;
        case Op::stvx: case Op::stvxl: store(e, "PPC_GUEST_VSTX("); return true;
        case Op::lvebx: load(e, "PPC_GUEST_VLEX(uint8_t, "); return true;
        case Op::lvehx: load(e, "PPC_GUEST_VLEX(uint16_t, "); return true;
        case Op::lvewx: load(e, "PPC_GUEST_VLEX(uint32_t, "); return true;
        case Op::stvebx: store(e, "PPC_GUEST_VSTEX(uint8_t, "); return true;
        case Op::stvehx: store(e, "PPC_GUEST_VSTEX(uint16_t, "); return true;
        case Op::stvewx: store(e, "PPC_GUEST_VSTEX(uint32_t, "); return true;
        case Op::lvlx: case Op::lvlxl: load_part(e, "L"); return true;
        case Op::lvrx: case Op::lvrxl: load_part(e, "R"); return true;
        case Op::stvlx: case Op::stvlxl: store_part(e, "L"); return true;
        case Op::stvrx: case Op::stvrxl: store_part(e, "R"); return true;
        case Op::lvsl: load(e, "ppc_vcount_left("); return true;
        case Op::lvsr: load(e, "ppc_vcount_right("); return true;
        case Op::dst: case Op::dstst: case Op::dss: return true;        // hints for the cache, which the Cell's own unit ignores
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
