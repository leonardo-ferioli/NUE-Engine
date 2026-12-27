// What a VectorUnit keeps of its code memory between programs: the instructions it has met, taken apart, and what is known about each start.
#pragma once

#include "execute/core.hpp"

#include <unordered_set>

namespace nue::legacy::ps2::vu {

using NativeFunction = uint32_t (*)(VectorUnit& unit);

class Interpreter {
public:
    explicit Interpreter(VectorUnit& unit) : unit_(unit) {}

    // The translation of the program that begins at `start`, or null. The first time a start is met, and `met` is told of a program without one.
    NativeFunction native(std::span<const VectorUnit::Native> natives, uint32_t start);
    // flow.cpp: from `start` to the end of the program
    uint32_t run(uint32_t start, uint32_t limit);
    void changed(uint32_t address, uint32_t bytes);

private:
    struct Step { Instruction i; Execute upper = nullptr, lower = nullptr; bool ready = false; };
    enum class Known : uint8_t { nothing, translated, interpreted, told };                       // told: and `met` has been called

    void prepare();                                              // the vectors, when the unit runs for the first time
    const Step& step(uint32_t at) {
        Step& s = steps_[at >> 3];
        if (!s.ready) [[unlikely]] take_apart(s, at);
        return s;
    }
    void take_apart(Step& s, uint32_t at);
    void begin_kick(Core& c);
    void tell(uint32_t start);

    VectorUnit& unit_;
    std::vector<Step> steps_;                                    // one for each eight bytes of the code memory
    std::vector<uint8_t> copy_;                                  // of the code memory as it was when the rest of this was made: `changed` compares with it
    std::vector<Known> known_;                                   // for each start
    std::vector<NativeFunction> functions_;
    size_t natives_seen_ = 0;
    std::unordered_set<uint64_t> told_;                          // programs that `met` knows, by their start and hash
    VuRegisters nobody_;                                         // behind the window of a unit 0 that was not given a unit 1
    bool kick_missed_ = false;
};

}  // namespace nue::legacy::ps2::vu
