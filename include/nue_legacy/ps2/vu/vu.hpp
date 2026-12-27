// The PlayStation 2's vector units as processors: programs that the game uploads (VIF command MPG) and starts (MSCAL, vcallms). Unit 0 has 4 KiB of code and 4 of data and shares its registers with the EE's
// coprocessor 2; unit 1 has 16 and 16 and hands finished primitives to the graphics chip (XGKICK).
#pragma once

#include "nue_legacy/ps2/ps2.hpp"

#include <functional>
#include <vector>

namespace nue::legacy::ps2 {

struct VuRegisters {
    mips::Vec4 vf[32] = {};                                // vf[0] = (0, 0, 0, 1)
    uint16_t vi[16] = {};
    mips::Vec4 acc = {};
    mips::Fpr32 q = {}, p = {}, i = {};
    uint32_t r = 0x3F800000, status = 0, mac = 0, clip = 0;
};

class VectorUnit {
public:
    // `code` and `data`: the unit's memories, in the EE's arena (0x11000000 up). Sizes are powers of two.
    VectorUnit(unsigned number, std::span<uint8_t> code, std::span<uint8_t> data) : number_(number), code_(code), data_(data) { registers.vf[0].f32[3] = 1.0f; }

    VuRegisters registers;
    uint32_t top = 0, itop = 0;                            // what XTOP and XITOP read: VIF writes them before a start, in quadwords
    // XGKICK: a graphics packet begins at this quadword of the data memory (unit 1). Called when the instruction runs.
    std::function<void(uint32_t quadword)> kick;

    // Runs the program at byte address `start` of the code memory to its end (the E bit and one instruction more). Returns the cycles it took. A program that does not end within
    // `limit` cycles stops the machine with its address.
    uint32_t run(uint32_t start, uint32_t limit = 1u << 24);
    uint32_t next() const { return next_; }                 // where MSCNT goes on: after the last program's end
    // The code memory changed: what was prepared for the old programs is forgotten.
    void code_changed(uint32_t address, uint32_t bytes);

    // A program that nue_ps2_vu_recomp translated (module ps2_vu_recomp). It stands for the code memory from byte `begin` on, `bytes` long, whose mips::code_hash is `hash`, when a program is started at
    // `start`. `function` does what run() does and returns the cycles. run() looks for one the first time it meets a start after the code changed, and interprets when there is none.
    struct Native { uint32_t start = 0, begin = 0, bytes = 0; uint64_t hash = 0; uint32_t (*function)(VectorUnit& unit) = nullptr; };
    void add_natives(std::span<const Native> natives) { natives_.insert(natives_.end(), natives.begin(), natives.end()); }
    // Called once for each program that is interpreted, with the bytes it can reach: a port writes them to a folder, and the tool translates the folder.
    std::function<void(uint32_t start, uint32_t begin, std::span<const uint8_t> code)> met;
    void set_next(uint32_t address) { next_ = address; }    // for a native function: where MSCNT goes on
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
    uint32_t next_ = 0;
};

}  // namespace nue::legacy::ps2
