// The geometry engine as coprocessor 2 of the PlayStation: its two banks of registers and its commands. What they mean is the console's (nue_legacy/ps1/gte/gte.hpp, through its runtime header); the I/O processor
// of the PlayStation 2 has none, and the decoder refuses these words there.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

bool emit_gte(Unit& u, const Instruction& i) {
    if (u.profile != Profile::r3000a) return false;
    if (i.op() == 0x32) { u.line("MIPS_GTE_WRITE_DATA(%u, %s);", i.rt(), u.load(i, 32).c_str()); return true; }                                                        // lwc2
    if (i.op() == 0x3A) { u.line("%s;", u.store(i, 32, "MIPS_GTE_READ_DATA(" + std::to_string(i.rt()) + ")").c_str()); return true; }                                 // swc2
    if (i.op() != 0x12) return false;
    switch (i.rs()) {
    case 0: u.write32(i.rt(), "MIPS_GTE_READ_DATA(" + std::to_string(i.rd()) + ")"); return true;                                                                    // mfc2
    case 2: u.write32(i.rt(), "MIPS_GTE_READ_CONTROL(" + std::to_string(i.rd()) + ")"); return true;                                                                 // cfc2
    case 4: u.line("MIPS_GTE_WRITE_DATA(%u, %s);", i.rd(), u.read32(i.rt()).c_str()); return true;                                                                   // mtc2
    case 6: u.line("MIPS_GTE_WRITE_CONTROL(%u, %s);", i.rd(), u.read32(i.rt()).c_str()); return true;                                                                // ctc2
    default: break;
    }
    if (i.rs() < 16) return false;
    u.line("MIPS_GTE_COMMAND(%s, 0x%07Xu);", u.place(i.address).c_str(), i.word & 0x1FFFFFFu);
    return true;
}

}  // namespace nue::legacy::mips::recomp
