// The PlayStation 2's vector units as processors: programs that the game uploads (VIF command MPG) and starts (MSCAL, vcallms). Unit 0 has 4 KiB of code and 4 of data and shares its registers with the EE's
// coprocessor 2; unit 1 has 16 and 16 and hands finished primitives to the graphics chip (XGKICK).
//
//   decode.hpp       one instruction, taken apart                timing.hpp     what a program sees of the pipelines
//   operations.hpp   what each instruction does                  reach.hpp      which bytes belong to a program
#pragma once

#include "nue_legacy/ps2/ps2.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace nue::legacy::ps2 {

namespace vu { class Interpreter; }

struct VuRegisters {
    mips::Vec4 vf[32] = {};                                // vf[0] = (0, 0, 0, 1)
    uint16_t vi[16] = {};
    mips::Vec4 acc = {};
    mips::Fpr32 q = {}, p = {}, i = {};
    uint32_t r = 0x3F800000, status = 0, mac = 0, clip = 0;
    uint8_t acc_over = 0;                                  // lanes of acc whose last sum went over the largest number: bit 3 is x .. bit 0 w (mips/ops/ee_float.hpp)
};

class VectorUnit {
public:
    // `code` and `data`: the unit's memories, in the EE's arena (0x11000000 up). Sizes are powers of two.
    VectorUnit(unsigned number, std::span<uint8_t> code, std::span<uint8_t> data);
    ~VectorUnit();

    VuRegisters registers;                                 // between programs: what the last one left, with everything that was still on its way
    uint32_t top = 0, itop = 0;                            // what XTOP and XITOP read: VIF writes them before a start, in quadwords
    // XGKICK: a graphics packet begins at this quadword of the data memory (unit 1). Called when the transfer begins, which is after the instruction that follows XGKICK: what that one stores is part of the packet.
    std::function<void(uint32_t quadword)> kick;
    // Unit 0 sees the registers of unit 1 in its data memory, from quadword 0x400 on: whose they are. Null: a set of registers that nobody else sees.
    VectorUnit* unit1 = nullptr;
    // Bits of the upper word that stop a program where they stand: 0x10000000 (D), 0x08000000 (T), when the EE asks for it in FBRST. The program ends with that instruction, `stopped` has the bits, and next() is the one after
    // it. `stopped` is 0 after an ordinary end.
    uint32_t stops = 0, stopped = 0;

    // Runs the program at byte address `start` of the code memory to its end (the E bit and one instruction more). Returns the cycles it took. A program that does not end within
    // `limit` cycles stops the machine with its address.
    uint32_t run(uint32_t start, uint32_t limit = 1u << 24);
    uint32_t next() const { return next_; }                 // where MSCNT goes on: after the last program's end
    // The code memory changed: what was prepared for the old programs is forgotten. The same bytes once more change nothing.
    void code_changed(uint32_t address, uint32_t bytes);

    // A program that nue_ps2_vu_recomp translated (module ps2_vu_recomp). It stands for the code memory from byte `begin` on, `bytes` long, whose mips::code_hash is `hash`, when a program is started at
    // `start`. `function` does what run() does and returns the cycles. run() looks for one the first time it meets a start after the code changed, and interprets when there is none, or when `stops` is set.
    struct Native { uint32_t start = 0, begin = 0, bytes = 0; uint64_t hash = 0; uint32_t (*function)(VectorUnit& unit) = nullptr; };
    void add_natives(std::span<const Native> natives) { natives_.insert(natives_.end(), natives.begin(), natives.end()); }
    // Called once for each program that is interpreted, with the bytes it can reach: a port writes them to a folder, and the tool translates the folder.
    std::function<void(uint32_t start, uint32_t begin, std::span<const uint8_t> code)> met;
    // For a native function: where MSCNT goes on; the limit of this run; how a program that exceeded it ends (the instruction at `at` is the next one).
    void set_next(uint32_t address) { next_ = address; }
    uint32_t limit() const { return limit_; }
    [[noreturn]] void never_ends(uint32_t at) const;
    // Copies between this unit's registers and the EE's coprocessor 2 (unit 0): before and after a program that vcallms started.
    void take(const EeContext& ctx);
    void give(EeContext& ctx) const;

    unsigned number() const { return number_; }
    std::span<uint8_t> code() const { return code_; }
    std::span<uint8_t> data() const { return data_; }
private:
    unsigned number_;
    std::span<uint8_t> code_, data_;
    std::vector<Native> natives_;
    uint32_t next_ = 0, start_ = 0, limit_ = 0;
    std::unique_ptr<vu::Interpreter> interpreter_;
};

}  // namespace nue::legacy::ps2
