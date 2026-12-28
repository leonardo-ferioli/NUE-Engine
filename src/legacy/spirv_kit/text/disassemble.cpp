// A module as lines of text. It asks nothing of the module but that instructions follow one another: what is wrong with one stands behind it.
#include "nue_legacy/spirv_kit/disassemble.hpp"

#include "isa/opcodes.hpp"
#include "text/names.hpp"

#include <vector>

namespace nue::legacy::spirv {
namespace {

constexpr uint32_t kMagic = 0x07230203;
constexpr size_t kOffsetWidth = 8, kResultWidth = 20;

std::string to_right(const std::string& s, size_t width) { return std::string(width > s.size() ? width - s.size() : 0, ' ') + s; }
std::string line_start(uint32_t at) { return to_right(std::to_string(at), kOffsetWidth) + ": "; }

std::string quoted(std::span<const uint32_t> words) {
    std::string s = "\"";
    for (const char c : isa::read_text(words)) {
        if (c == '\n') { s += "\\n"; continue; }
        if (c == '"' || c == '\\') s += '\\';
        s += c;
    }
    return s + "\"";
}

// Whether there is a whole instruction at a word.
bool fits(std::span<const uint32_t> words, uint32_t at) { return at < words.size() && words[at] >> 16 && words[at] >> 16 <= words.size() - at; }

struct Cut {
    std::vector<isa::Piece> pieces;
    std::string trouble;
    Id type = 0, result = 0;
    std::span<const uint32_t> rest;                           // the words after those two

    void read(std::span<const uint32_t> all) {
        trouble = isa::cut(all, pieces);
        const bool typed = !pieces.empty() && pieces[0].kind == 'T';
        const size_t before = typed ? 1 : 0;                  // the result comes after its type
        type = typed ? all[1] : 0;
        result = pieces.size() > before && pieces[before].kind == 'R' ? all[pieces[before].at] : 0;
        rest = all.subspan(1 + before + (result ? 1 : 0));
    }
};

struct Line {
    const text::Names& names;
    std::span<const uint32_t> words;
    const std::vector<isa::Piece>& pieces;
    std::string out;

    uint32_t op() const { return words[0] & 0xffff; }
    void add(const std::string& s) { out += " " + s; }
    std::string table(char kind, uint32_t value) const {
        const char* name = isa::name_of(kind, value);
        return name ? name : std::to_string(value);
    }
    std::string mask(char kind, uint32_t value) const {
        if (!value) return table(kind, 0);
        std::string s;
        for (uint32_t b = 0; b < 32; ++b) if (value >> b & 1) s += (s.empty() ? "" : "|") + table(kind, 1u << b);
        return s;
    }

    // The words after an instruction inside OpSpecConstantOp are operands of that one, ids for the most part.
    void inner(size_t first) {
        const isa::OpInfo* info = isa::find(words[pieces[first].at]);
        const char* shape = info ? info->shape : "";
        for (int i = 0; i < 2 && (*shape == 'T' || *shape == 'R'); ++i) ++shape;
        for (size_t i = first + 1; i < pieces.size(); ++i) {
            const uint32_t v = words[pieces[i].at];
            add(*shape == 'i' ? names.show(v) : std::to_string(v));
            if (*shape && shape[1] != '*') ++shape;
        }
    }

    void operands() {
        char after = 0;                                       // the letter of the operand that a number belongs to, and its value
        uint32_t of = 0;
        for (size_t i = 0; i < pieces.size(); ++i) {
            const isa::Piece& piece = pieces[i];
            const uint32_t v = words[piece.at];
            switch (piece.kind) {
                case 'R': break;                              // stands in front
                case 'T': case 'i': add(names.show(v)); break;
                case 'n':
                    if (after == 'D' && of == DecBuiltIn) add(table('b', v));
                    else if (op() == 331 || op() == 332) add(names.show(v));      // OpExecutionModeId, OpDecorateId
                    else add(std::to_string(v));
                    break;
                case 's': add(quoted(words.subspan(piece.at, piece.count))); break;
                case 'c': add(names.number(words[1], words.subspan(piece.at, piece.count))); break;
                case 'x': add(i && names.is_glsl(words[pieces[i - 1].at]) ? table('x', v) : std::to_string(v)); break;
                case 'q': add(isa::op_name(v)); inner(i); return;
                case 'A': case 'M': case 'F': case 'L': case 'l': add(mask(piece.kind, v)); break;
                default: add(table(piece.kind, v)); break;
            }
            if (piece.kind != 'n') { after = piece.kind; of = v; }
        }
    }
};

}  // namespace

std::string disassemble(std::span<const uint32_t> words) {
    if (words.size() < 5) return "; no SPIR-V: " + std::to_string(words.size()) + " words, fewer than its header has\n";
    if (words[0] != kMagic) return "; no SPIR-V: the first word is " + std::to_string(words[0]) + ", not 0x07230203\n";
    std::string out = "; SPIR-V " + std::to_string(words[1] >> 16 & 0xff) + "." + std::to_string(words[1] >> 8 & 0xff) + ", ids below " + std::to_string(words[3]) + ", "
        + std::to_string(words.size()) + " words\n";
    text::Names names;
    Cut c;
    // The head of a module speaks of what comes later, so that the names are gathered first.
    for (uint32_t at = 5; fits(words, at); at += words[at] >> 16) {
        c.read(words.subspan(at, words[at] >> 16));
        if (c.trouble.empty()) names.learn(words[at] & 0xffff, c.type, c.result, c.rest);
    }
    uint32_t at = 5;
    for (; fits(words, at); at += words[at] >> 16) {
        const std::span<const uint32_t> all = words.subspan(at, words[at] >> 16);
        c.read(all);
        Line line{names, all, c.pieces, {}};
        line.operands();
        if (!c.trouble.empty()) {
            const size_t read = c.pieces.empty() ? 1 : c.pieces.back().at + c.pieces.back().count;
            for (size_t i = read; i < all.size(); ++i) line.add(std::to_string(all[i]));
            line.add("; " + c.trouble);
        }
        out += line_start(at) + to_right(c.result ? names.show(c.result) : "", kResultWidth) + (c.result ? " = " : "   ") + isa::op_name(words[at] & 0xffff) + line.out + "\n";
    }
    if (at < words.size())
        out += line_start(at) + "; " + isa::op_name(words[at] & 0xffff) + (words[at] >> 16 ? " goes beyond the end of the module" : " with no words, and nothing after it can be read") + "\n";
    return out;
}

}  // namespace nue::legacy::spirv
