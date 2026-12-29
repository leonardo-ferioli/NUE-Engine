// A port's own list of functions, one on a line, and the symbols.txt of a project of decomp-toolkit, which has the same in other words.
#include "nue_legacy/dol/loader/executables.hpp"

#include "names/words.hpp"
#include "read.hpp"

#include <utility>

namespace nue::legacy::dol {
namespace {
using namespace loader;

// `80003100 120 __start`, `80003220 main`. With three words or more the second one is the size when it can be: a name comes last because it may hold blanks.
bool plain(std::string_view line, Symbol& s) {
    std::string_view rest = line;
    if (!hexadecimal(take_word(rest), s.address) || rest.empty()) return false;
    std::string_view behind = rest;
    uint32_t size = 0;
    if (hexadecimal(take_word(behind), size) && !behind.empty()) {
        s.size = size;
        rest = behind;
    }
    s.name = rest;
    s.function = true;
    return true;
}

// `__start = .init:0x80003100; // type:function size:0x120 scope:global`
bool toolkit(std::string_view line, size_t equals, Symbol& s) {
    s.name = trim(line.substr(0, equals));
    std::string_view rest = line.substr(equals + 1);
    const size_t end = rest.find(';');
    if (s.name.empty() || end == std::string_view::npos) return false;
    const std::string_view place = trim(rest.substr(0, end));
    const size_t colon = place.rfind(':');
    if (colon != std::string_view::npos) s.section = place.substr(0, colon);
    if (!hexadecimal(colon == std::string_view::npos ? place : place.substr(colon + 1), s.address)) return false;
    rest = rest.substr(end + 1);
    while (!(rest = trim(rest)).empty()) {
        const std::string_view word = take_word(rest);
        if (word == "type:function") s.function = true;
        else if (word.starts_with("size:") && !hexadecimal(word.substr(5), s.size)) return false;
    }
    return true;
}
}  // namespace

bool parse_symbols(std::string_view text, std::vector<Symbol>& out, std::string* error) {
    out.clear();
    std::vector<Symbol> all;
    for (uint32_t number = 1; !text.empty(); ++number) {
        const std::string_view line = trim(take_line(text));
        if (line.empty() || line.starts_with('#') || line.starts_with("//")) continue;
        Symbol s;
        const size_t equals = line.find(" = ");
        if (equals == std::string_view::npos ? !plain(line, s) : !toolkit(line, equals, s))
            return give(error, "symbols: line %u is no `address size name`: %.80s", number, std::string(line).c_str());
        all.push_back(std::move(s));
    }
    out = std::move(all);
    return true;
}

}  // namespace nue::legacy::dol
