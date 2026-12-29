// What the layer has of what a title imports.   nue_ps4_imports <eboot.bin or prx>...
// Prints tables in Markdown, one per library of the console and one line per function, with its state. Several files make one table, and what one of them has is not asked of
// the layer: give it eboot.bin and the title's own modules together. Reads only their symbols; runs nothing and decrypts nothing.
#include "nue_legacy/ps4/bridge/host_program.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/loader/module_file.hpp"
#include "nue_legacy/ps4/system/system.hpp"
// The other modules are here if they are built (CMakeLists.txt).
#ifdef NUE_PS4_TOOL_HAS_GFX
#include "nue_legacy/ps4/gfx/gfx.hpp"
#endif
#ifdef NUE_PS4_TOOL_HAS_AUDIO
#include "nue_legacy/ps4/audio/audio.hpp"
#endif
#ifdef NUE_PS4_TOOL_HAS_INPUT
#include "nue_legacy/ps4/input/input.hpp"
#endif
#ifdef NUE_PS4_TOOL_HAS_NET
#include "nue_legacy/ps4/net/network.hpp"
#endif

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

NUE_PS4_HOST_PROGRAM()

using namespace nue::legacy::ps4;
namespace {

using Wanted = std::map<std::string, std::map<std::string, bool>>;          // library -> NID, and whether it is a variable
using Own = std::set<std::pair<std::string, std::string>>;                  // library and NID of what the given files have themselves
using Names = std::map<std::string, std::string>;                           // NID -> the name, from the tables of the layer

void add_modules() {
    add_system();
#ifdef NUE_PS4_TOOL_HAS_GFX
    add_graphics({.gpu = nullptr, .processor_thread = false});
#endif
#ifdef NUE_PS4_TOOL_HAS_AUDIO
    add_audio({.silent = true});
#endif
#ifdef NUE_PS4_TOOL_HAS_INPUT
    add_input({});
#endif
#ifdef NUE_PS4_TOOL_HAS_NET
    add_network();
#endif
}

bool read(const char* path, Wanted& wanted, Own& own) {
    std::ifstream f(path, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(f)), {});
    loader::ModuleFile m;
    std::string error;
    if (bytes.empty() || !loader::parse_module({reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()}, path, m, error)) {
        std::fprintf(stderr, "%s\n", bytes.empty() ? (std::string(path) + ": there is no such file, or nothing in it").c_str() : error.c_str());
        return false;
    }
    for (const loader::Symbol& s : m.symbols) {
        if (s.nid.empty() || s.library.empty()) continue;
        if (s.defined) own.insert({s.library, s.nid});
        else wanted[s.library][s.nid] = s.type == 1 || s.type == 6;
    }
    return true;
}

struct Counts {
    int own = 0, state[3] = {};
    void add(const Counts& o) { own += o.own; for (int i = 0; i < 3; ++i) state[i] += o.state[i]; }
    std::string text() const {
        std::string s = std::to_string(state[0]) + " done, " + std::to_string(state[1]) + " accepted, " + std::to_string(state[2]) + " missing";
        return own ? s + ", " + std::to_string(own) + " in the title's own files" : s;
    }
};

Counts print(const std::string& library, const std::map<std::string, bool>& functions, const Own& own, const Names& names) {
    static constexpr const char* kStates[] = {"done", "accepted", "missing"};
    Counts counts;
    std::map<std::string, std::string> lines;                               // by name, those without one at the end
    for (const auto& [nid, variable] : functions) {
        const auto known = names.find(nid);
        const std::string name = known == names.end() ? nid : known->second;
        std::string line = "| `" + name + "` | ";
        if (own.count({library, nid})) {
            ++counts.own;
            line += "the title's own |";
        } else {
            const Export* const e = find_export(library, nid);
            const Status s = e ? e->status : Status::Missing;
            ++counts.state[int(s)];
            line += kStates[int(s)] + std::string(" | ") + (e && e->note ? e->note : "") + (variable ? (e && e->note && *e->note ? "; a variable" : "a variable") : "");
        }
        lines[(known == names.end() ? "~" : "") + name] = line + " |\n";
    }
    std::printf("#### `%s`: %s\n\n| Function | State | Notes |\n|---|---|---|\n", library.c_str(), counts.text().c_str());
    for (const auto& [name, line] : lines) std::fputs(line.c_str(), stdout);
    std::fputs("\n", stdout);
    return counts;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fputs("nue_ps4_imports <eboot.bin or prx, decrypted>...\n", stderr); return 2; }
    add_modules();
    Names names;
    for_each_export([](void* user, const char*, const Export& e) { static_cast<Names*>(user)->emplace(std::string(std::string_view(nid_of(e.name))), e.name); }, &names);
    Wanted wanted;
    Own own;
    for (int i = 1; i < argc; ++i) if (!read(argv[i], wanted, own)) return 1;
    Counts total;
    for (const auto& [library, functions] : wanted) total.add(print(library, functions, own, names));
    std::printf("Total: %s.\n", total.text().c_str());
    return 0;
}
