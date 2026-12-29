// What an instruction reads and writes of the general registers, the flags and memory: for the questions that need no values.
#pragma once
#include <cstdint>

namespace nue::legacy::arm::tool::a64::find {

struct Effect {
    enum Memory : uint8_t {
        None,
        Load, Store,                // through `base`; `bytes` for each register
        LoadExclusive, StoreExclusive,
        Atomic,                     // reads and writes
        System,                     // anything: system calls, cache maintenance, calls
    } memory = None;
    uint32_t reads = 0, writes = 0;                         // a bit for each of x0 to x30; bit 31 is sp. The zero register is in neither
    bool reads_flags = false, writes_flags = false;
    bool waits = false;                                     // a hint or a barrier: nothing but time
    bool vector = false;                                    // moves vector registers, or works on them
    uint8_t base = 31, first = 31, second = 31;             // of a load or store: the base register (31: sp), and the general registers that move (31: none, or zero)
    uint8_t bytes = 0;
    bool literal = false;                                   // a load from a place that the instruction names
    bool moves = false;                                     // base += moves_by, before the access or behind it
    bool pair = false, sign = false, behind = false;        // behind: the base moves behind the access
    int64_t offset = 0, moves_by = 0;                       // of the access from the base; with an index register the offset is not known:
    bool indexed = false;
};

Effect effect(uint32_t word);

}  // namespace nue::legacy::arm::tool::a64::find
