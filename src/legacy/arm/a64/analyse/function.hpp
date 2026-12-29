// What the analysis says about a 64-bit module, and all that the emitter knows.
#pragma once
#include "a64/insn.hpp"
#include "tool/unit.hpp"

#include <map>
#include <set>

namespace nue::legacy::arm::tool::a64 {

class Image {
public:
    explicit Image(const Program& program) : program_(program) {}
    bool code(uint64_t offset) const;
    bool constant(uint64_t offset, uint64_t bytes) const;               // in the file and never written
    uint64_t read(uint64_t offset, uint32_t bytes) const;               // little-endian; 0 outside the file
    Insn instruction(uint32_t offset) const { return decode(offset, uint32_t(read(offset, 4))); }
    const Program& program() const { return program_; }
private:
    const Program& program_;
};

enum class Way : uint8_t {
    Return,             // ret with the x30 that the function was entered with
    ReturnOrGo,         // ret or br through a register that may hold it: compared with x30 at entry first
    Go,                 // ret whose x30 comes from elsewhere (longjmp, the unwinder's last step): a64_go
    Jump,               // br out of the function: a tail call through a pointer
    Switch,             // br to one of `targets`, in this function
};
struct CodeFunction {
    uint32_t offset = 0, size = 0;
    std::string name;
    std::map<uint32_t, Way> ways;                                       // of every ret and br
    std::map<uint32_t, std::set<uint32_t>> switches;                    // by the offset of the br
    std::set<uint32_t> labels;                                          // offsets in it that something jumps to
    std::set<uint32_t> resumes;                                         // landing pads, and return points of setjmp and its relatives
    std::set<uint32_t> after_word;                                      // a bl followed by a data word that its callee reads and skips: the offset of the bl
    std::set<uint32_t> spins;                                           // branches back that close a loop only another thread can end
    bool part = false;                                                  // the rest of another function, from a place in it that something outside goes to
    bool guess = false;                                                 // nobody calls it: a pointer names it, or it fills a gap
    bool returns = true;                                                // false: nobody comes back from a call of it
    bool contains(int64_t o) const { return o >= int64_t(offset) && o < int64_t(offset) + size; }
};
struct Analysis {
    std::map<uint32_t, CodeFunction> functions;                         // by offset
    std::map<uint32_t, std::string> stubs;                              // PLT stubs: offset, the name of the import
    std::set<uint32_t> returns_twice;                                   // setjmp and what behaves like it: functions, stubs of them, thunks to them
    std::map<uint32_t, uint32_t> constants;                             // tables and literals between the code: offset, bytes
    const CodeFunction* find(int64_t offset) const { const auto it = functions.find(uint32_t(offset)); return it == functions.end() || offset < 0 ? nullptr : &it->second; }
};

// README.md in this folder says what is recognised. What the analysis finds about functions that never come back goes into unit.options.no_return, where the emitter looks;
// problems and notes go into the unit, and <program>.analysis.txt into options.out.
Analysis analyse(Unit& unit, const Image& image);

}  // namespace nue::legacy::arm::tool::a64
