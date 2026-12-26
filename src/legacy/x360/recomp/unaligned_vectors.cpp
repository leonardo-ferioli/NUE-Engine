// Unaligned vector accesses. The console has no such instruction: lvlx loads the bytes up to the end of a 16-byte block, lvrx those of the next one, and vor joins them. Translated one by one
// that is two loads, two shuffles, a test and an OR; the host does it with one load. Stores (stvlx, stvrx) are the same the other way round.
//
// Works on the emitted C++ of one function. The two addresses must be 16 apart. That is tested by the emitted code, not here: the compiler removes the test when the distance is a constant it can
// see, and otherwise the two halves are joined as before.
#include "pch.h"
#include "recompiler.h"
#include <map>
#include <string_view>

namespace
{
    std::string_view Mnemonic(std::string_view line, std::string_view& operands)
    {
        if (!line.starts_with("\t// ")) return {};
        line.remove_prefix(4);
        const size_t space = line.find(' ');
        operands = space == line.npos ? std::string_view{} : line.substr(space + 1);
        return line.substr(0, space);
    }

    // "v13,r4,r11" -> 13, for the operand with that number; -1 when it is not a vector register
    int VectorOperand(std::string_view operands, int index)
    {
        while (index-- > 0)
        {
            const size_t comma = operands.find(',');
            if (comma == operands.npos) return -1;
            operands.remove_prefix(comma + 1);
        }
        if (operands.empty() || operands[0] != 'v') return -1;
        int n = 0;
        size_t i = 1;
        for (; i < operands.size() && operands[i] >= '0' && operands[i] <= '9'; ++i) n = n * 10 + operands[i] - '0';
        return i == 1 ? -1 : n;
    }

    void Replace(std::string& s, std::string_view from, std::string_view to)
    {
        const size_t at = s.find(from);
        if (at != s.npos) s.replace(at, from.size(), to);
    }
}

void Recompiler::FuseUnalignedVectors(std::string& text, size_t& loads, size_t& stores)
{
    if (text.find("\t// lvrx") == text.npos && text.find("\t// stvrx") == text.npos) return;

    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();)
    {
        const size_t end = std::min(text.find('\n', at), text.size() - 1) + 1;
        lines.emplace_back(text.substr(at, end - at));
        at = end;
    }

    struct Half { bool left; size_t line; };
    std::map<int, Half> loaded;                 // registers that hold one half
    std::map<int, bool> addresses;              // registers whose address is kept in eavN
    int storeRegister = -1;                     // half of a store waiting for the other one
    bool storeLeft = false, storeAddress = false;
    size_t storeLine = 0, lastStore = 0;

    auto lineWith = [&](size_t from, std::string_view what)
        {
            for (size_t i = from + 1; i < lines.size() && i < from + 5 && !lines[i].starts_with("\t// "); ++i)
                if (lines[i].find(what) != std::string::npos) return i;
            return size_t(0);
        };

    size_t prologue = 0;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (!prologue && lines[i].find("PPC_FUNC_PROLOGUE") != std::string::npos) prologue = i;
        if (!lines[i].starts_with("\t// "))
        {
            // a place other code jumps to, or a call
            if (lines[i].starts_with("loc_") || lines[i].find("(ctx, base)") != std::string::npos || lines[i].find("PPC_CALL_") != std::string::npos)
            {
                loaded.clear();
                storeRegister = -1;
            }
            continue;
        }
        std::string_view operands;
        const std::string_view line = std::string_view(lines[i]).substr(0, lines[i].size() - 1);
        const std::string_view name = Mnemonic(line, operands);
        const int first = VectorOperand(operands, 0);

        if (name.starts_with("lvlx") || name.starts_with("lvrx"))
        {
            loaded[first] = { name[2] == 'l', i };
            storeRegister = -1;
            continue;
        }
        if (name.starts_with("stvlx") || name.starts_with("stvrx"))
        {
            const bool left = name[3] == 'l';
            const size_t here = lineWith(i, left ? "ppc_store_left(" : "ppc_store_right(");
            if (here && storeRegister == first && storeLeft != left)
            {
                const size_t before = lineWith(storeLine, storeLeft ? "ppc_store_left(" : "ppc_store_right(");
                lines[before] = "\teas = ea;\n";
                Replace(lines[here], left ? "ppc_store_left(base, ea" : "ppc_store_right(base, ea", left ? "ppc_store_pair(base, ea, eas" : "ppc_store_pair(base, eas, ea");
                storeAddress = true;
                storeRegister = -1;
                ++stores;
            }
            else
            {
                storeRegister = here ? first : -1;
                storeLeft = left;
                storeLine = i;
            }
            lastStore = i;
            continue;
        }
        if (name.starts_with("st") || name.starts_with("dcbz"))
        {
            lastStore = i;
            storeRegister = -1;
            continue;
        }
        if (name.starts_with("l")) storeRegister = -1;          // a load must not move before the first half of the store

        if (name == "vor" || name == "vor128")
        {
            const int a = VectorOperand(operands, 1), b = VectorOperand(operands, 2);
            const auto x = loaded.find(a), y = loaded.find(b);
            const size_t here = lineWith(i, "simde_mm_or_si128(");
            if (here && x != loaded.end() && y != loaded.end() && x->second.left != y->second.left && std::min(x->second.line, y->second.line) > lastStore)
            {
                for (const auto& half : { x, y })
                {
                    const size_t load = lineWith(half->second.line, "PPC_GUEST_VLOAD(");
                    if (!load) continue;                        // already part of another pair
                    Replace(lines[load], "PPC_GUEST_VLOAD(", "PPC_HALF_VLOAD(");
                    lines[load].insert(0, fmt::format("\teav{} = temp.u32;\n", half->first));
                    addresses[half->first] = true;
                }
                Replace(lines[here], "simde_mm_or_si128(", fmt::format("ppc_load_pair(base, eav{}, eav{}, ", (x->second.left ? a : b), (x->second.left ? b : a)));
                ++loads;
            }
        }
        if (first >= 0)
        {
            loaded.erase(first);
            if (first == storeRegister) storeRegister = -1;
        }
    }
    if (addresses.empty() && !storeAddress) return;

    for (const auto& [n, _] : addresses) lines[prologue] += fmt::format("\tuint32_t eav{}{{}};\n", n);
    if (storeAddress) lines[prologue] += "\tuint32_t eas{};\n";
    text.clear();
    for (const std::string& l : lines) text += l;
}
