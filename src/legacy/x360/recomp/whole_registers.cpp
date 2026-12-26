// General registers that are locals, always read and written as 64 bits: r3.u32 becomes uint32_t(r3.u64).
//
// The two mean the same, but a union that is also accessed by its lower half makes clang keep the halves as two variables. Copying such a register to ctx is then
// two 32-bit stores, and the function that was called reads all 64 bits at once: the processor cannot take that from its store queue and waits until both have
// reached the cache, a dozen cycles for every argument.
#include "pch.h"
#include "recompiler.h"
#include <array>
#include <string_view>

namespace
{
    bool Word(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

    // Length of a register name at the start of s (r0-r31, ctr), or 0.
    size_t Name(std::string_view s)
    {
        if (s.starts_with("ctr")) return s.size() > 3 && Word(s[3]) ? 0 : 3;
        if (s.empty() || s[0] != 'r') return 0;
        size_t n = 1;
        while (n < s.size() && s[n] >= '0' && s[n] <= '9') ++n;
        return n == 1 || (n < s.size() && Word(s[n])) ? 0 : n;
    }

    constexpr std::array<std::pair<std::string_view, std::string_view>, 6> kParts{ { { "u32", "uint32_t" }, { "s32", "int32_t" }, { "u16", "uint16_t" }, { "s16", "int16_t" }, { "u8", "uint8_t" }, { "s8", "int8_t" } } };

    void Convert(std::string_view s, std::string& out)
    {
        for (size_t p = 0; p < s.size();)
        {
            const size_t n = p != 0 && (Word(s[p - 1]) || s[p - 1] == '.') ? 0 : Name(s.substr(p));
            const std::string_view type = [&]
                {
                    if (n != 0 && p + n < s.size() && s[p + n] == '.')
                        for (const auto& [part, name] : kParts)
                            if (s.substr(p + n + 1).starts_with(part) && (p + n + 1 + part.size() == s.size() || !Word(s[p + n + 1 + part.size()])))
                                return name;
                    return std::string_view();
                }();
            if (type.empty())
            {
                out += s[p++];
                continue;
            }
            const std::string_view name = s.substr(p, n);
            size_t end = p + n + 1;
            while (end < s.size() && Word(s[end])) ++end;
            const std::string_view after = s.substr(end);
            const size_t semicolon = s.find(';', end);
            if (after.starts_with(" = ") && semicolon != s.npos && (type == "uint32_t" || type == "int32_t"))
            {
                // The upper half stays, as it did. r1 has none: it is an address the port gave out.
                out += name;
                out += ".u64 = ";
                if (name != "r1")
                    out += fmt::format("({}.u64 & 0xFFFFFFFF00000000) | ", name);
                out += "uint32_t(";
                Convert(s.substr(end + 3, semicolon - end - 3), out);
                out += ")";
                p = semicolon;
            }
            else if (after.starts_with(" = ") || after.starts_with("++") || after.starts_with("--") || (after.size() > 2 && after[0] == ' ' && after[2] == '=' && std::string_view("+-*/|&^%").find(after[1]) != std::string_view::npos))
            {
                out += s.substr(p, end - p);        // any other way to write to a part: left as it is
                p = end;
            }
            else
            {
                out += fmt::format("{}({}.u64)", type, name);
                p = end;
            }
        }
    }
}

void Recompiler::WholeRegisters(std::string& text)
{
    std::string out;
    out.reserve(text.size() + text.size() / 8);
    for (size_t at = 0; at < text.size();)
    {
        size_t end = text.find('\n', at);
        end = end == text.npos ? text.size() : end + 1;
        const std::string_view line = std::string_view(text).substr(at, end - at);
        if (line.starts_with("\t//")) out += line;
        else Convert(line, out);
        at = end;
    }
    text = std::move(out);
}
