// The Nintendo 64's signal processor: a second MIPS core with vector registers that runs microcode from the game, in 4 KiB of code memory and 4 KiB of data memory. An interpreter: it runs any game's
// microcode without knowing it. A port that wants speed can put a recompiled function in its place for a microcode it knows (set_native).
#pragma once

#include "nue_legacy/n64/n64.hpp"

#include <functional>

namespace nue::legacy::n64 {

class Rsp {
public:
    struct Vector { alignas(16) uint16_t lane[8]; };       // lane 0 is the first in memory (bytes 0 and 1)
    struct Accumulator { alignas(16) uint16_t high[8], middle[8], low[8]; };

    // `rdram`: the console's memory, for the DMA that microcode starts. DMEM and IMEM may lie in the machine's arena; both are big-endian bytes, 4096 each.
    Rsp(uint8_t* dmem, uint8_t* imem, std::span<uint8_t> rdram) : dmem_(dmem), imem_(imem), rdram_(rdram) {}

    // State, for tests and for whoever starts a program.
    uint32_t r[32] = {};
    Vector v[32] = {};
    Accumulator acc = {};
    uint16_t vco = 0, vcc = 0;
    uint8_t vce = 0;
    int16_t div_in = 0, div_out = 0;
    bool div_double = false;
    uint32_t pc = 0;                                       // 12 bits
    uint32_t status = 1;                                   // SP_STATUS as it reads: bit 0 halted, 1 broke, 7-14 signals

    enum class Stop : uint8_t { broke, halted, limit };
    // Runs from pc until `break`, until the program halts itself, or for `limit` instructions.
    Stop run(uint64_t limit);
    uint64_t instructions() const { return count_; }       // of the last run

    // Loads and runs a task as the console does: the task's 64 bytes at DMEM 0xFC0, the microcode's data at DMEM 0, its text at IMEM 0x80, start at 0x1080.
    Stop run_task(const Task& task, uint64_t limit = 100000000);

    // The commands that graphics microcode sends to the RDP: [start, end) in RDRAM, or in DMEM when `from_dmem`. Without a listener they are dropped.
    std::function<void(uint32_t start, uint32_t end, bool from_dmem)> rdp;
    // A function that stands for the microcode whose text has this hash (mips::code_hash of its first 0x1000 bytes or its whole size, whichever is less). It returns false to let the interpreter run.
    void set_native(uint64_t text_hash, std::function<bool(Rsp& rsp, const Task& task)> function);

    uint8_t* dmem() { return dmem_; }
    uint8_t* imem() { return imem_; }
    std::span<uint8_t> rdram() { return rdram_; }
    uint32_t read_control(unsigned reg);                   // coprocessor 0: the SP and DP registers, 0 to 15
    void write_control(unsigned reg, uint32_t value);
private:
    uint8_t* dmem_;
    uint8_t* imem_;
    std::span<uint8_t> rdram_;
    uint32_t control_[16] = {};
    uint64_t count_ = 0;
    std::vector<std::pair<uint64_t, std::function<bool(Rsp&, const Task&)>>> native_;
};

}  // namespace nue::legacy::n64
