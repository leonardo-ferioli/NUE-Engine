#include "tool/statistics.hpp"

#include <algorithm>
#include <map>
#include <string_view>

namespace nue::legacy::arm::tool {
namespace {
bool hex(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'); }
bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// The comment that stands in front of an instruction, if this line has one: where it begins and what has to stay of the line. A32: `    // 08001234 mov r0, #1`, a line of
// its own. A64: `    {  // 1010 add x0, x1, x2`.
size_t comment_of(std::string_view line, bool wide) {
    const std::string_view before = wide ? "    {  // " : "    // ";
    if (!line.starts_with(before)) return std::string_view::npos;
    size_t digits = before.size();
    while (digits < line.size() && hex(line[digits])) ++digits;
    if (digits == before.size() || digits >= line.size() || line[digits] != ' ' || (!wide && digits - before.size() != 8)) return std::string_view::npos;
    return wide ? 5 : 0;
}

// How often each reason comes, the most frequent first.
std::string by_reason(const std::vector<std::string>& list) {
    std::map<std::string, size_t> count;
    for (const std::string& s : list) ++count[reason(s)];
    std::vector<std::pair<std::string, size_t>> order(count.begin(), count.end());
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::string text;
    for (const auto& [what, times] : order) text += fmt::format("  {:>8}  {}\n", times, what);
    return text;
}
}  // namespace

void count_instructions(Unit& u, bool drop) {
    const bool wide = u.program.isa == Isa::A64;
    for (auto& [key, text] : u.code) {
        uint32_t count = 0;
        std::string rest;
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size() - 1) + 1;
            const std::string_view line = std::string_view(text).substr(at, end - at);
            const size_t comment = comment_of(line, wide);
            if (comment != std::string_view::npos) ++count;
            if (drop) {
                if (comment == std::string_view::npos) rest += line;
                else if (comment) rest.append(line.substr(0, comment)).append("\n");
            }
            at = end;
        }
        u.instructions[key] = count;
        if (drop) text = std::move(rest);
    }
}

std::string reason(const std::string& problem) {
    std::string_view s = problem;
    s = s.substr(0, std::min(s.find('\n'), s.find(". ")));
    // The function in front: a name without spaces.
    if (const size_t colon = s.find(": "); colon != std::string_view::npos && s.substr(0, colon).find(' ') == std::string_view::npos && !s.starts_with("[") && !s.starts_with("landing_points:") &&
        !s.starts_with("long_branches:")) s.remove_prefix(colon + 2);
    // Numbers: words of hexadecimal digits with a figure among them, or eight letters long. Not the 64 of 64-bit.
    std::string text;
    for (size_t i = 0; i < s.size();) {
        if (!letter(s[i])) { text += s[i++]; continue; }
        size_t end = i;
        while (end < s.size() && letter(s[end])) ++end;
        const std::string_view w = s.substr(i, end - i), digits = w.starts_with("0x") ? w.substr(2) : w;
        const bool number = !digits.empty() && std::all_of(digits.begin(), digits.end(), hex) && (digits.size() == 8 || std::any_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })) &&
                            !(end < s.size() && s[end] == '-');
        text += number ? std::string_view("#") : w;
        i = end;
    }
    // "not translated: # vadd.f32 s0, s1, s2", "refused: # # ldr x1, [x1]: why", "# add pc, pc, r0, lsl #: a jump through a table" without the operands.
    for (const std::string_view start : {"not translated: ", "refused: ", ""}) {
        if (!text.starts_with(start)) continue;
        size_t name = start.size();
        while (text.compare(name, 2, "# ") == 0) name += 2;
        const size_t why = text.find(": ", name), end = std::min(text.find(' ', name), why);
        if (start.empty() && (name == 0 || why == std::string::npos || text.compare(why, 8, ": a jump") != 0)) break;
        std::string shorter = std::string(start) + text.substr(name, end == std::string::npos ? end : end - name);
        if (why != std::string::npos) shorter += text.substr(why);
        return shorter;
    }
    return text;
}

std::string statistics(const Unit& u) {
    uint64_t instructions = 0, bytes = 0, registers = 0, loads = 0, stores = 0;
    size_t kept = 0, refused = 0;
    for (const auto& [key, count] : u.instructions) instructions += count;
    for (const auto& [key, text] : u.code) bytes += text.size();
    for (const auto& [key, k] : u.kept) {
        kept += k.registers != 0;
        refused += !k.refused.empty();
        registers += k.registers;
        loads += k.loads;
        stores += k.stores;
    }
    std::string text = fmt::format("program       {}, {}\nfunctions     {}\nentries       {}\ninstructions  {}\nbytes of C++  {}", u.program.name, isa_name(u.program.isa), u.code.size(), u.entries.size(), instructions, bytes);
    if (instructions) text += fmt::format(", {:.1f} an instruction", double(bytes) / double(instructions));
    text += fmt::format("\ncode files    {}\n", code_files(u));
    if (!u.kept.empty()) {
        text += fmt::format("in locals     {} functions", kept);
        if (kept) text += fmt::format(" with {:.1f} registers each, {} loads, {} stores", double(registers) / double(kept), loads, stores);
        text += fmt::format("; not understood: {}; nothing to gain: {}\n", refused, u.kept.size() - kept - refused);
    }
    // What the analysis says of the whole program begins with its name; the rest is about functions and places.
    std::vector<std::string> notes;
    std::string whole;
    for (const std::string& n : u.notes) {
        if (n.starts_with(u.program.name + ": ")) whole += "  " + n.substr(u.program.name.size() + 2) + "\n";
        else notes.push_back(n);
    }
    text += fmt::format("unresolved    {}\n", u.problems.size()) + by_reason(u.problems);
    text += fmt::format("notes         {}\n", notes.size()) + by_reason(notes);
    if (!whole.empty()) text += "analysis\n" + whole;
    return text;
}

std::string function_list(const Unit& u) {
    std::map<uint64_t, std::string_view> own;
    for (const Function& f : u.program.functions) if (!f.name.empty()) own[f.address] = f.name;
    std::string text = fmt::format("{:>10} {:>12} {:>10} {:>9}  function\n", "address", "instructions", "C++ bytes", "in locals");
    for (const auto& [key, code] : u.code) {
        const auto count = u.instructions.find(key);
        const auto kept = u.kept.find(key);
        const auto name = u.names.find(key);
        text += fmt::format("{:>10} {:>12} {:>10} {:>9}  {}", fmt::format("{:08X}", key), count == u.instructions.end() ? 0 : count->second, code.size(), kept == u.kept.end() ? 0 : kept->second.registers,
                            name == u.names.end() ? std::string_view() : std::string_view(name->second));
        if (const auto named = own.find(key); named != own.end()) text += fmt::format("  {}", named->second);
        text += "\n";
    }
    return text;
}

}  // namespace nue::legacy::arm::tool
