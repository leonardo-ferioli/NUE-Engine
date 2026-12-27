// Loads and stores of the vector unit, and the moves between its registers, its control registers and the general ones. None of them uses prefixes up or looks at them.
//
// The register of a load or store lies in two places: bits 16-20, and at the end of the word bits 0-1 for a single, bit 0 for a quad. Bit 1 of a quad's is something else: of lvl.q and svl.q it makes lvr.q and svr.q, and
// of sv.q the form that writes past the cache, which is the same here. So the offset counts in words.
#include "emit/vfpu.hpp"

namespace nue::legacy::mips::recomp::vfpu {

static void quad_half(Unit& u, const Instruction& i, const std::string& at, unsigned reg, bool store) {
    const bool memory = u.where(i) == Place::memory, right = (i.word & 2) != 0;
    if (store) {
        u.line("ops::vfpu::%s(%s, %s, [&](uint32_t to_, uint32_t word_) { %s(to_, word_); });", right ? "svr" : "svl", get(reg, 4).c_str(), at.c_str(), memory ? "MIPS_RAM_STORE_U32" : "MIPS_STORE_U32");
    } else {
        u.line("{");
        u.line("    const uint32_t at_ = %s;", at.c_str());
        ++u.indent;
        put(u, std::string("ops::vfpu::") + (right ? "lvr(" : "lvl(") + (memory ? "MIPS_RAM_LOAD_U128" : "MIPS_LOAD_U128") + "(at_), at_)", reg, 4);
        --u.indent;
        u.line("}");
    }
}

bool emit_moves(Unit& u, const Instruction& i) {
    const unsigned op = i.op();
    if (op == 0x34) {
        const unsigned which = i.word >> 16 & 0x3FF;
        if (which == 0x50) {                                                                // vmfvc: a register that does not exist is 0
            const unsigned from = vs(i);
            if (from < 16) u.line("%s = ops::vfpu::number(ctx.vfpu_control[%u]);", element(vd(i)).c_str(), from);
            else u.line("%s = 0;", element(vd(i)).c_str());
            return true;
        }
        if (which == 0x51) {                                                                // vmtvc
            if (vd(i) < 16) u.line("ops::vfpu::write_control(ctx, %u, ops::vfpu::bits(%s));", vd(i), element(vs(i)).c_str());
            return true;
        }
        return false;
    }
    if (op == 0x12) {
        const unsigned reg = i.word & 0x7F;
        const bool control = (i.word & 0x80) != 0;
        if (i.rs() == 0x03) {                                                               // mfv, mfvc; vsync2 is mfvc of a register that does not exist
            if (!control) u.write32(i.rt(), "ops::vfpu::bits(" + element(reg) + ")");
            else if (reg < 16) u.write32(i.rt(), "ctx.vfpu_control[" + std::to_string(reg) + "]");
            return true;
        }
        if (i.rs() == 0x07) {                                                               // mtv, mtvc
            if (!control) u.line("%s = ops::vfpu::number(%s);", element(reg).c_str(), u.read32(i.rt()).c_str());
            else if (reg < 16) u.line("ops::vfpu::write_control(ctx, %u, %s);", reg, u.read32(i.rt()).c_str());
            return true;
        }
        return false;                                                                       // the branches: condition_vfpu
    }

    Instruction words = i;                                                                  // the offset without what else is in its last bits
    words.word &= ~3u;
    const unsigned single = i.rt() | (i.word & 3) << 5, quad = i.rt() | (i.word & 1) << 5;
    const auto quad_half_of = [&](bool store) {
        Instruction half = words;
        half.word |= i.word & 2;
        quad_half(u, half, u.address(words), quad, store);
        return true;
    };
    switch (op) {
    case 0x32: u.line("%s = ops::vfpu::number(%s);", element(single).c_str(), u.load(words, 32).c_str()); return true;                                   // lv.s
    case 0x3A: u.line("%s;", u.store(words, 32, "ops::vfpu::bits(" + element(single) + ")").c_str()); return true;                                   // sv.s
    case 0x36: put(u, "ops::vfpu::loaded(" + u.load(words, 128) + ")", quad, 4); return true;                                                         // lv.q
    case 0x3E: u.line("%s;", u.store(words, 128, "ops::vfpu::quad_of(" + get(quad, 4) + ")").c_str()); return true;                                   // sv.q
    case 0x35: return quad_half_of(false);
    case 0x3D: return quad_half_of(true);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp::vfpu
