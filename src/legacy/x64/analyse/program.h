// What the analysis of nue_x64_recomp produces and its emitter consumes: the functions of an image, their instructions, labels and jump tables.
//
// x86-64 has no alignment to rely on: an instruction can start at any byte, and a wrong start decodes to plausible garbage. So code is only ever decoded from
// a known start, following control flow. The stages, in order (analyse.cpp runs them):
//
//   find_function_starts   unwind data, entry point, exports, initializers, relocated pointers into code, the configuration       analyse/starts.cpp
//   build_functions        recursive descent from each start: instructions, labels, calls and tail calls; new starts feed back      analyse/blocks.cpp
//   find_jump_tables       the indirect jumps that are a switch: their targets become labels, their bytes become data               analyse/jump_tables.cpp
//   mark_no_return         calls that never come back end a path                                                                    analyse/noreturn.cpp
//   prune                  a start inside an instruction of straight code is not a start                                            analyse/prune.cpp
//   compute_flag_liveness  which status flags each instruction really has to compute                                               analyse/liveness.cpp
//
// A stage reports what it cannot stand behind with Program::problem; the tool then ends with an error unless the configuration allows unresolved code.
#pragma once
#include "../image/image.h"
#include "../recomp/config.h"

#include <Zydis/Zydis.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nue::x64recomp {

// The status flags as bits, in the positions of RFLAGS, which are also Zydis's ZYDIS_CPUFLAG_*: a mask from ZydisAccessedFlags can be used as it is.
enum Flag : uint32_t { kCF = 1u << 0, kPF = 1u << 2, kAF = 1u << 4, kZF = 1u << 6, kSF = 1u << 7, kDF = 1u << 10, kOF = 1u << 11, kStatusFlags = kCF | kPF | kAF | kZF | kSF | kOF,
                      kAllFlags = kStatusFlags | kDF };

// One instruction, decoded. It is large (about 1 KB), so nobody keeps it: the analysis stores a Step and decodes again when it needs the operands.
struct Decoded {
    uint64_t rva = 0;
    ZydisDecodedInstruction info{};
    ZydisDecodedOperand operands[ZYDIS_MAX_OPERAND_COUNT]{};

    uint64_t next() const { return rva + info.length; }
    bool is(ZydisMnemonic m) const { return info.mnemonic == m; }
    // Of the status flags: the ones it reads, the ones it writes or leaves undefined.
    uint32_t flags_read() const { return info.cpu_flags ? info.cpu_flags->tested & kAllFlags : 0; }
    uint32_t flags_written() const {
        return info.cpu_flags ? (info.cpu_flags->modified | info.cpu_flags->set_0 | info.cpu_flags->set_1 | info.cpu_flags->undefined) & kAllFlags : 0;
    }
};

struct JumpTable {
    enum Kind : uint8_t { Relative32, ImageRelative32, Absolute64 };
    uint64_t jump = 0;                       // the indirect jmp
    uint64_t table = kNone;                  // kNone: the targets are known, the place of the table is not
    uint64_t index_table = kNone;            // a table of bytes in front of it (two-level)
    Kind kind = Relative32;
    std::vector<uint64_t> targets;           // RVAs, as many as entries, with repeats
    bool bounded = false;                    // the number of entries comes from a check in the code, not from a guess
};

enum class Flow : uint8_t {
    Next,            // goes on to the next instruction
    Jump,            // jmp to `target`, inside the function
    Branch,          // jcc, loop, jrcxz: `target` or the next instruction
    Call,            // call `target` (a function of the image) and go on
    CallIndirect,    // call through a register or memory
    TailCall,        // jmp to another function: `target`
    TailIndirect,    // jmp through a register or memory that is not a switch: an import thunk, a virtual thunk
    Switch,          // jmp through a jump table: Function::tables has it
    Return,          // ret
    Stop,            // ud2, int3, hlt, a call that never returns: nothing follows
};

// One instruction of a function with what the analysis knows of it. A large title has tens of millions: keep it small.
struct Step {
    uint64_t rva = 0;
    uint64_t target = kNone;                 // RVA, where `flow` has one
    const Import* import = nullptr;          // CallIndirect and TailIndirect through an import slot
    uint32_t live_flags = kStatusFlags;      // of the flags this instruction writes, the ones somebody reads before they are written again
    uint8_t length = 0;
    Flow flow = Flow::Next;
    bool returns = true;                     // Call, CallIndirect: false when the callee never comes back; what follows is not reached from here

    uint64_t next() const { return rva + length; }
    // Control can go on to the instruction after it.
    bool falls_through() const { return flow == Flow::Next || flow == Flow::Branch || ((flow == Flow::Call || flow == Flow::CallIndirect) && returns); }
};

struct Function {
    uint64_t rva = 0;
    std::vector<Extent> parts;              // its extent and the fragments that belong to it (cold parts), in address order
    std::vector<Step> steps;                // every instruction reached, sorted by rva
    std::vector<uint64_t> labels;           // RVAs inside it that need a label: targets of jumps and of tables, resume points. Sorted, unique
    std::vector<uint64_t> resume;           // the labels the dispatch at the top can reach; empty for nearly every function
    std::vector<JumpTable> tables;
    bool no_return = false;
    bool moves_stack = false;               // it sets rsp in another way than a compiler's prologue and epilogue do: its returns and tail jumps may leave
                                            // through another frame (an unwinder, longjmp), so the generated code compares rsp with the one at its entry
    bool plain_memory = false;
    bool flags_cross_calls = false;
    std::string host_symbol;                // not empty: the port provides it, nothing is emitted

    const Step* at(uint64_t address) const {
        size_t low = 0, high = steps.size();
        while (low < high) {
            const size_t middle = (low + high) / 2;
            if (steps[middle].rva < address) low = middle + 1; else high = middle;
        }
        return low < steps.size() && steps[low].rva == address ? &steps[low] : nullptr;
    }
};

struct Program {
    Image image;
    Config config;
    std::map<uint64_t, Function> functions;          // by RVA
    std::vector<Extent> data_in_code;                // proven jump tables and the like: never decoded
    std::vector<std::string> problems;

    void problem(uint64_t rva, const char* format, ...);       // analyse/program.cpp; `rva` kNone: about the whole image
    std::string symbol(uint64_t rva) const;                    // the C++ name of the function that starts there: "title_00001040", or the port's own
    bool is_data(uint64_t rva) const {
        for (const Extent& e : data_in_code)
            if (rva >= e.begin && rva < e.end) return true;
        return false;
    }
    Function* function_at(uint64_t rva) { auto it = functions.find(rva); return it == functions.end() ? nullptr : &it->second; }
    const Function* function_at(uint64_t rva) const { auto it = functions.find(rva); return it == functions.end() ? nullptr : &it->second; }
};

// analyse/decode.cpp: one instruction at an RVA of an executable section. False: no instruction starts there (undecodable, privileged, outside the code).
bool decode(const Image& image, uint64_t rva, Decoded& out);
// The instruction as text, for comments and messages: "mov eax, dword ptr [rbx+0x10]".
std::string text_of(const Decoded& code);
// The address a direct branch or call goes to, or the address a RIP-relative memory operand names; kNone when the operand is neither.
uint64_t target_of(const Decoded& code, unsigned operand);

// ---- the stages
// Fills Program::functions with an empty Function per start it knows, `parts` set where the unwind data gives the extent.
void find_function_starts(Program& program);                  // analyse/starts.cpp
// Decodes every function in Program::functions, and those that turn up on the way. Calls find_jump_tables for each function until it adds nothing.
void build_functions(Program& program);                       // analyse/blocks.cpp
// The switches among the TailIndirect steps of `function`: turns their flow into Switch, adds a JumpTable, marks the table's bytes in data_in_code. Returns the
// targets that are new, for build_functions to go on from.
std::vector<uint64_t> find_jump_tables(Program& program, Function& function);      // analyse/jump_tables.cpp
// Asked at every call while a function is being decoded.
bool never_returns(const Program& program, const Step& call);  // analyse/noreturn.cpp
void mark_no_return(Program& program);                        // analyse/noreturn.cpp: after the first pass, functions whose every path ends in a call that never returns
void prune(Program& program);                                 // analyse/prune.cpp
void compute_flag_liveness(const Program& program, Function& function);   // analyse/liveness.cpp: fills Step::live_flags
bool write_analysis(const Program& program, const std::string& path, std::string& error);   // analyse/report.cpp: Config::emit_analysis_path

// analyse/analyse.cpp: all of it. False when there are problems and the configuration does not allow them.
bool analyse(Program& program);

}  // namespace nue::x64recomp
