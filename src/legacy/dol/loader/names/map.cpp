// The linker map of CodeWarrior. Discs carry some of them, and Dolphin writes its own lists in the same form. It has up to four parts:
//
//   Link map of __start                          who needs whom, with the kind of each symbol. Not read
//   .text section layout                         one table for each section of the program:
//     Starting        Virtual  File              (some versions write no column for the file)
//     address  Size   address  offset
//     ---------------------------------
//     00000000 000034 80003100 00000100  4 name <tab>library.a object.o
//     00000010 000000 80003110 00000110    label (entry of name) <tab>library.a object.o
//     UNUSED   000024 ........ ........    name library.a object.o
//   Memory map:                                  the sections. Not read
//   Linker generated symbols:                    name address
//
// Which lines there are, and what may be missing in them, is after decomp-toolkit's map.rs (LICENSE-decomp-toolkit.md).
#include "nue_legacy/dol/loader/executables.hpp"

#include "names/words.hpp"
#include "read.hpp"

#include <utility>

namespace nue::legacy::dol {
namespace {
using namespace loader;
constexpr std::string_view kLayout = " section layout", kEntryOf = "(entry of ";

bool code(std::string_view section) { return section.starts_with(".text") || section.starts_with(".init"); }

// A line of a table. `nothing`: it is understood, and there is no symbol in it.
enum class Line { symbol, nothing, strange };

Line read_symbol(std::string_view line, const std::string& section, Symbol& s) {
    std::string_view rest = line;
    const std::string_view first = take_word(rest);
    if (first == "Starting" || first == "address" || first.starts_with("---")) return Line::nothing;
    uint32_t inside = 0;
    if (first != "UNUSED" && !hexadecimal(first, inside)) return Line::strange;
    if (!hexadecimal(take_word(rest), s.size)) return Line::strange;
    const std::string_view address = take_word(rest);
    if (first == "UNUSED" || dots(address)) return dots(address) || hexadecimal(address, s.address) ? Line::nothing : Line::strange;     // the linker left it out
    if (address.size() != 8 || !hexadecimal(address, s.address)) return Line::strange;

    // The place in the file and the alignment may both be missing; the first has eight digits and begins with 0.
    std::string_view behind = rest;
    std::string_view word = take_word(behind);
    uint32_t offset = 0;
    if (word.size() == 8 && (dots(word) || (word[0] == '0' && hexadecimal(word, offset))) && !behind.empty()) {
        rest = behind;
        word = take_word(behind);
    }
    if (word.size() <= 5 && decimal(word) && !behind.empty()) rest = behind;
    if (rest.empty() || (rest[0] >= '0' && rest[0] <= '9')) return Line::strange;       // a line that ends too early: no name begins with a digit

    // A tab stands before the object. Where somebody made blanks of the tabs, the name ends with its first word.
    const size_t tab = rest.find('\t');
    std::string_view name = trim(rest.substr(0, tab)), object = tab == std::string_view::npos ? std::string_view() : trim(rest.substr(tab));
    if (tab == std::string_view::npos) {
        object = name;
        name = take_word(object);
    }
    bool entry = false;
    for (std::string_view* part : {&name, &object}) {
        const size_t from = part->find(kEntryOf), to = from == std::string_view::npos ? from : part->find(')', from);
        if (to == std::string_view::npos) continue;
        entry = true;
        *part = from == 0 ? trim(part->substr(to + 1)) : trim(part->substr(0, from));
    }
    if (name == "*fill*" || object == "*fill*" || object == "Linker Generated Symbol File" || name == section) return Line::nothing;     // the last: what an object adds to the section
    if (name.empty()) return Line::strange;
    s.name = name;
    s.object = object;
    s.section = section;
    s.function = code(section) && !name.starts_with('.') && (s.size != 0 || entry);
    return Line::symbol;
}
}  // namespace

bool parse_map(std::string_view text, std::vector<Symbol>& out, std::string* error, MapReport* report) {
    enum class Part { none, closure, table, memory, generated } part = Part::none;
    out.clear();
    MapReport r;
    std::string section;
    size_t symbols = 0;
    for (uint32_t number = 1; !text.empty(); ++number) {
        const std::string_view line = trim(take_line(text));
        if (line.empty()) continue;
        const auto strange = [&] { if (r.not_understood++ == 0) r.first = "line " + std::to_string(number) + ": " + std::string(line.substr(0, 80)); };
        if (line.ends_with(kLayout) && line.find_first_of(kBlanks) == line.size() - kLayout.size()) {
            part = Part::table;
            section = line.substr(0, line.size() - kLayout.size());
            ++r.tables;
        } else if (line.starts_with("Link map of ")) part = Part::closure;
        else if (line.starts_with("Memory map:")) part = Part::memory;
        else if (line.starts_with("Linker generated symbols:")) part = Part::generated;
        else if (part == Part::table) {
            Symbol s;
            const Line what = read_symbol(line, section, s);
            if (what == Line::symbol) { out.push_back(std::move(s)); ++symbols; }
            else if (what == Line::strange) strange();
        } else if (part == Part::generated) {
            Symbol s;
            std::string_view rest = line;
            s.name = take_word(rest);
            if (hexadecimal(rest, s.address)) { if (s.address) out.push_back(std::move(s)); }
            else if (!rest.empty() && !dots(rest)) strange();
        } else if (part == Part::none) strange();
    }
    if (report) *report = r;
    if (r.tables == 0) return give(error, "map: no table of a section (\".text section layout\"): this is no linker map of CodeWarrior");
    if (symbols == 0) return give(error, "map: %u tables, and no symbol in them", r.tables);
    return true;
}

}  // namespace nue::legacy::dol
