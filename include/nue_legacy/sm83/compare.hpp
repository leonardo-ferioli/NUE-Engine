// Whether translated code does what the interpreter does: two machines with the same input, one with the program and one with none, side by side. They are looked at behind every frame; when something is not the same the
// run begins once more, goes to that frame, and from there on one instruction at a time, up to the first one that leaves a difference. A tool for ports: it says where, it does not say why.
//
//   CompareOptions o;
//   o.program = &game_program;
//   o.make = [&] { return std::make_unique<MyMachine>(rom); };           a new machine at power on, always the same
//   o.input = [&](ComparedMachine& m, uint64_t frame) { ... };           the buttons of that frame, always the same
//   const Difference d = compare(o);
//   if (d.kind != Difference::Kind::none) puts(d.message().c_str());
//
// It proves that the translation is as good as the interpreter and nothing about the console. Everything has to run on guest time: a clock of the host or a random number is a difference by itself, and is reported as
// one that does not come back.
#pragma once

#include "nue_legacy/sm83/context.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace nue::legacy::sm83 {

// The console around a context, as the port has it.
class ComparedMachine {
public:
    virtual ~ComparedMachine() = default;
    virtual Context& context() = 0;
    // What the program cannot see (the picture, the sound, registers of the cartridge): the name of the first thing that is not as in `other`, a machine that `make` made too. Empty: nothing. Registers of the processor and
    // everything that Bus::peek shows from 8000 up are compared already.
    virtual std::string difference(ComparedMachine& other) { (void)other; return {}; }
};

struct CompareOptions {
    const Program* program = nullptr;
    std::function<std::unique_ptr<ComparedMachine>()> make;                             // `context().program` is set here, whatever it is
    std::function<void(ComparedMachine& machine, uint64_t frame)> input;                // before each frame, for each of the two; may be empty
    uint64_t frames = 600;
    uint64_t ticks = 140448;                                                            // of a frame
};

struct Difference {
    enum class Kind : uint8_t {
        none,
        instruction,                               // the one at `address` leaves it
        uncut,                                     // only when the code around it runs in one piece: it is after `now`, near `address`
        start,                                     // two new machines are not the same before anything ran
        unsteady,                                  // it was there and did not come back: something is not made of guest time and input
    };
    Kind kind = Kind::none;
    uint64_t frame = 0;                            // where it is; without a difference: how many were compared
    uint64_t now = 0;                              // guest time before the instruction
    bool in_memory = false;                        // else in the ROM, in `bank`
    uint16_t bank = 0, address = 0;
    std::string text;                              // the instruction: "LD A,(HL+)"
    std::string field, translated, interpreted;    // what is not the same, and its two values
    std::string message() const;                   // one line
};

Difference compare(const CompareOptions& options);

}  // namespace nue::legacy::sm83
