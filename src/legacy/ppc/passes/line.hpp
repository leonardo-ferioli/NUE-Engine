// Reads one line of the generated code: which registers it uses and writes, and whether the guest is left there.
//
// The passes work on the text and not on the instructions, because the text is what the C++ compiler sees. The rules it keeps are those of src/legacy/ppc/README.md:
// a register is called ctx.<name> wherever it is used, one statement per line, helpers do nothing to a register that is not named. What this reader does not
// know, a new helper that takes the context for one, it calls strange, and the function that has it keeps every register in the context: slower, and right.
#pragma once
#include "passes/registers.hpp"

#include <string_view>

namespace nue::legacy::ppc::tool::passes {

enum class Does : uint8_t {
    Nothing,            // that anybody outside sees
    Call, CallUnknown,  // a function of this program by its name; through the table
    Tail, TailUnknown,  // the same, and does not come back
    Return, Stop,
    Syscall, Trap,
    Mode,               // changes the rounding mode of the host
    Unit,               // gives the host to the scalar or to the vector unit of the Cell, when it is not there already: denormal numbers
    Helper,             // a function of the headers that takes registers from the context, or leaves them there: `needs`, `gives`
};

// `ctx` somewhere in a line.
struct Token {
    enum class Kind : uint8_t { None, Gpr, Fpr, Vr, Cr, Xer, Ctr, Lr, Field, Context, Strange } kind = Kind::None;
    uint32_t number = 0;
    size_t at = 0, end = 0;             // from "ctx" to the end of the register's name
    size_t after = 0;                   // past ".field"
    std::string_view field;             // "u32", "compare", ""
    bool is_register() const { return kind != Kind::None && kind < Kind::Field; }
};
// The next one at or after `from`, which moves past it.
Token next_token(std::string_view line, size_t& from);
// The line with what is inside strings and comments blanked. The same length.
std::string blanked(std::string_view line);
inline std::string_view stripped(std::string_view line) { while (!line.empty() && (line[0] == '\t' || line[0] == ' ')) line.remove_prefix(1); return line; }

struct Line {
    Regs named;                         // whatever it does with them
    Regs use, def, kill;                // read, or written in part; written; written as a whole, whatever happens in the line
    Regs home;                          // of `use`: registers of arguments that go to the function's frame as they are
    Regs needs, gives;                  // Does::Helper
    Does does = Does::Nothing;
    bool leaves = false;                // the next line is not reached from this one
    std::string_view callee;            // Call, Tail
    std::string_view label, jump;       // `loc_X:`, `goto loc_X;`
    std::string strange;                // what the reader does not know
};

class Reader {
public:
    // `tracked`: the registers the caller wants to hear about; the others are left out of the answer.
    Reader(const Profile& cpu, const Regs& tracked) : cpu_(cpu), abi_(abi(cpu)), tracked_(tracked) {}
    // `line` is blanked and stripped. `maybe`: it stands in a block that need not be run.
    Line read(std::string_view line, bool maybe = false) const;
    // The bits of the register that a token names; `whole` when its field is all of them.
    Regs bits(const Token& t, bool* whole = nullptr) const;

private:
    void access(std::string_view s, const Token& t, bool conditional, size_t& chained, Line& line) const;
    void helper(std::string_view s, const Token& t, Line& line) const;
    void macros(std::string_view s, bool conditional, Line& line) const;
    const Profile& cpu_;
    Abi abi_;
    Regs tracked_;
};

}  // namespace nue::legacy::ppc::tool::passes
