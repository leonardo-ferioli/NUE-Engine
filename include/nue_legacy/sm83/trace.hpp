// What a run had to interpret, for the next run of nue_sm83_recomp. Everything that has no translation goes through the interpreter, so it is the interpreter that knows what the tool missed: places of the ROM that the
// analysis did not reach, and code that the program put into memory. Run, write the trace, name it in `traces` of the configuration, translate again.
//
//   Trace trace;
//   trace.watch(machine.context());                       ... the machine runs ...
//   write trace.write() to a file; print trace.report(machine.context());
//
// The text, one thing in a line, `;` begins a comment, numbers are hexadecimal:
//
//   01:4A20                                      an instruction of the ROM: the bank that was shown, also at 0000 (20:0150), and the address
//   ram FF80 3E ?? E0 46 3E 28 3D 20 FD C9       instructions one behind the other in memory. ??: a byte of an operand that was not always the same
//   ram C123 *                                   the program writes other instructions there all the time: left to the interpreter
#pragma once

#include "nue_legacy/sm83/context.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::sm83 {

struct TraceOptions {
    unsigned versions = 4;                         // of the code at one address of memory, told apart by the opcode. With more it is `generated`
    unsigned behind = 64;                          // bytes behind the end of a run that are remembered, to know whether what is run there later was there every time
};

// Instructions one behind the other, that were all in memory, with these bytes, whenever one of them was interpreted. So a translation of the run that compares its bytes would have been taken every time.
struct TraceRun {
    uint16_t address = 0;
    std::vector<uint8_t> bytes;                    // 0 where `changed` is 1
    std::vector<uint8_t> changed;                  // 1: a byte of an operand that was another one at another time
    friend bool operator==(const TraceRun&, const TraceRun&) = default;
};

struct TracePlace {
    uint16_t bank = 0;                             // as it was shown; 0 for memory
    uint16_t address = 0;                          // from 8000 up: memory
    uint64_t times = 0;                            // 0: read from a file, and not met since
};

struct TraceCounters {
    // Instructions that the interpreter ran.
    uint64_t rom = 0, memory = 0;
    uint64_t generated = 0;                        // in memory, where there were too many versions
    uint64_t never = 0;                            // no translation can help: the one behind a HALT whose opcode is read twice, and opcodes that do not exist
    // Ticks. All others are translated code's.
    uint64_t interpreting = 0, asleep = 0, interrupts = 0;
};

class Trace {
public:
    explicit Trace(const TraceOptions& options = {});
    ~Trace();
    Trace(const Trace&) = delete;
    Trace& operator=(const Trace&) = delete;

    // From now on this trace hears of everything that the machine interprets. It has to be there until the machine is gone or has another observer.
    void watch(Context& c);
    const TraceCounters& counters() const;

    std::vector<TracePlace> places() const;        // of the ROM, by bank and address
    std::vector<TraceRun> runs() const;            // by address
    std::vector<uint16_t> generated() const;
    std::vector<TracePlace> most_frequent(size_t count = 20) const;
    // For people: how much was interpreted, asleep and translated since watch(), and the places that cost most.
    std::string report(const Context& c, size_t count = 20) const;

    std::string write() const;
    // Adds what a text has to what is known already: the traces of several runs become one. False with a message ("line 3: ...") when a line is none of the above; what stands before that line is added then.
    // A place at 8000 or above without bytes, as other tools write them, says nothing that could be translated, and is passed over.
    bool read(std::string_view text, std::string* error);

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace nue::legacy::sm83
