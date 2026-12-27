// `analysis` of the configuration: what was found, in the words that the configuration takes, so that a part of it can be copied there, or all of it be given to another tool.
#include "analyse/analysis.hpp"
#include "analyse/walk.hpp"

#include <fstream>

namespace nue::legacy::sm83::recomp {
namespace {

// A text of TOML. Symbol files hold whatever a linker was given.
std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        const unsigned n = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') out += std::string("\\") + c;
        else if (n < 0x20 || n >= 0x7F) out += "\\u" + hex(n, 4);
        else out += c;
    }
    return out + "\"";
}

std::string where_text(const Location& where) { return "bank = 0x" + hex(where.bank, 2) + "\naddress = 0x" + hex(where.address, 4) + "\n"; }

const char* why(Found found) {
    switch (found) {
        case Found::far_call: return "a call into another bank";
        case Found::table: return "a table";
        case Found::inline_arguments: return "past the arguments of a call";
        case Found::pointer: return "an address in memory or on the stack";
        case Found::symbol: return "the symbol file";
        case Found::trace: return "a trace";
        case Found::configured: return "the configuration";
        default: return nullptr;                                   // found again by any walk
    }
}

}  // namespace

bool write_analysis(const std::string& path, const Analysis& analysis) {
    std::ofstream f(path, std::ios::binary);
    f << "# What nue_sm83_recomp found: " << analysis.code.size() << " instructions, " << analysis.unresolved.size() << " places that are left to the run loop. The tables below are those of its configuration;\n"
      << "# the places that are reached by a plain jump or call from 0100 or from one of these are not listed.\n";
    for (const Location& where : analysis.entries) {
        const auto site = analysis.code.find(where);
        if (site == analysis.code.end()) continue;
        const auto name = analysis.names.find(where);
        const bool named = name != analysis.names.end() && !name->second.empty();
        const char* const reason = why(site->second.found);
        if (!reason && !named) continue;
        f << "\n[[entry]]" << (reason ? std::string("          # ") + reason : std::string()) << "\n" << where_text(where);
        if (named) f << "name = " << quoted(name->second) << "\n";
    }
    for (const auto& [where, name] : analysis.names) {             // in the middle of a line, where nobody jumps to
        if (!name.empty() && analysis.code.count(where) && !analysis.entries.count(where)) f << "\n[[entry]]\n" << where_text(where) << "name = " << quoted(name) << "\n";
    }
    for (const TableFound& t : analysis.tables) {
        if (!t.plain) {
            f << "\n# A table of another shape is at " << name(t.where) << ", with " << t.entries << " entries. What they lead to is listed above.\n";
            continue;
        }
        f << "\n[[jump_table]]\n" << where_text(t.where) << "entries = " << t.entries << "\n";
        if (t.target_bank >= 0) f << "target_bank = 0x" << hex(unsigned(t.target_bank), 2) << "\n";
    }
    if (!analysis.unresolved.empty()) f << "\n# Left to the run loop:\n";
    for (const Unresolved& u : analysis.unresolved) f << "#   " << name(u.where) << "  " << u.why << "\n";
    f.close();
    return !f.fail();
}

}  // namespace nue::legacy::sm83::recomp
