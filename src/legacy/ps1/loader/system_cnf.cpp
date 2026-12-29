// SYSTEM.CNF: lines of text that end with CR, LF or both.
//
//   BOOT = cdrom:\SLUS_123.45;1 argument
//   TCB = 4
//   EVENT = 10
//   STACK = 801FFF00
//
// How the files on discs differ from that, and what the console makes of it: there is a space before the `=` or none; the path ends at the first space or tab and the rest of the line is the argument (the kernel
// keeps 127 characters of each); numbers are hexadecimal and end at the first other character ("10H" exists); a line without a value counts as missing. A zero ends the text. The first line that begins with a word is the one that counts.
#include "nue_legacy/ps1/loader/exe.hpp"

#include <algorithm>
#include <string_view>

namespace nue::legacy::ps1 {

namespace {
constexpr size_t kLongest = 127;                                             // of a path and of an argument, in the kernel's memory

bool blank(char c) { return c == ' ' || c == '\t'; }
std::string_view without_blanks(std::string_view s) {
    while (!s.empty() && blank(s.front())) s.remove_prefix(1);
    return s;
}

// What follows the `=` of the line that begins with `word`; empty when there is none.
std::string_view value_of(std::string_view text, std::string_view word) {
    while (!text.empty()) {
        const size_t end = std::min(text.find_first_of("\r\n"), text.size());
        std::string_view line = without_blanks(text.substr(0, end));
        text.remove_prefix(end == text.size() ? end : end + 1);
        if (line.substr(0, word.size()) != word) continue;
        line = without_blanks(line.substr(word.size()));
        return line.empty() || line.front() != '=' ? std::string_view() : without_blanks(line.substr(1));
    }
    return {};
}

void number(std::string_view text, std::string_view word, uint32_t* out) {
    uint32_t value = 0;
    bool any = false;
    for (const char c : value_of(text, word)) {
        unsigned digit;
        if (c >= '0' && c <= '9') digit = unsigned(c - '0');
        else if (c >= 'a' && c <= 'f') digit = unsigned(c - 'a') + 10;
        else if (c >= 'A' && c <= 'F') digit = unsigned(c - 'A') + 10;
        else break;
        value = value << 4 | digit;
        any = true;
    }
    if (any) *out = value;
}
}  // namespace

SystemCnf parse_system_cnf(const std::string& whole) {
    const std::string_view text = std::string_view(whole).substr(0, whole.find('\0'));
    SystemCnf cnf;
    number(text, "TCB", &cnf.threads);
    number(text, "EVENT", &cnf.events);
    number(text, "STACK", &cnf.stack);
    const std::string_view boot = value_of(text, "BOOT");
    size_t end = 0;
    while (end < boot.size() && !blank(boot[end])) ++end;
    if (end && end <= kLongest) {
        cnf.boot = std::string(boot.substr(0, end));
        if (end < boot.size()) cnf.argument = std::string(boot.substr(end + 1, kLongest));
    }
    return cnf;
}

}  // namespace nue::legacy::ps1
