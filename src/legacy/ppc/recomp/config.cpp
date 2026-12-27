// The configuration file. README.md lists the keys; an unknown one is an error, because a misspelt option that does nothing costs an afternoon.
#include "recomp/unit.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <functional>

namespace nue::legacy::ppc::tool {
namespace {
using Reader = std::function<bool(const toml::node&)>;

Reader flag(bool& to) { return [&to](const toml::node& n) { if (const auto v = n.value<bool>()) { to = *v; return true; } return false; }; }
bool read_number(const toml::node& n, uint32_t& to) {
    const auto v = n.value<int64_t>();
    if (!v || *v < 0 || *v > 0xFFFFFFFFll) return false;
    to = uint32_t(*v);
    return true;
}
Reader number(uint32_t& to) { return [&to](const toml::node& n) { return read_number(n, to); }; }
Reader addresses(std::set<uint32_t>& to) {
    return [&to](const toml::node& n) {
        const toml::array* list = n.as_array();
        if (!list) return false;
        for (const toml::node& e : *list) { uint32_t v = 0; if (!read_number(e, v)) return false; to.insert(v); }
        return true;
    };
}

using Keys = std::map<std::string, Reader, std::less<>>;
// Every key of a table through its reader. A key nobody knows is an error: a misspelt option must not pass for one that is off.
bool read_table(const toml::table& table, const Keys& keys, const std::string& where, std::string& what) {
    for (const auto& [key, node] : table) {
        const auto k = keys.find(key.str());
        if (k == keys.end()) what = "unknown option " + std::string(key.str()) + " in " + where;
        else if (!k->second(node)) what = "wrong kind of value for " + std::string(key.str()) + " in " + where;
        else continue;
        return false;
    }
    return true;
}
}  // namespace

bool read_options(const std::filesystem::path& path, Options& o, std::string* error) {
    const auto give = [&](const std::string& what) { if (error) *error = path.string() + ": " + what; return false; };
    toml::parse_result parsed = toml::parse_file(path.string());
    if (!parsed) return give(std::string(parsed.error().description()));
    const std::filesystem::path folder = path.parent_path();
    const auto file = [&](std::filesystem::path& to) -> Reader { return [&to, folder](const toml::node& n) { if (const auto v = n.value<std::string>()) { to = folder / *v; return true; } return false; }; };
    const Keys keys = {
        {"program", file(o.program)}, {"out", file(o.out)}, {"files", number(o.files)}, {"comments", flag(o.comments)}, {"allow_unresolved", flag(o.allow_unresolved)},
        {"slow_above", number(o.slow_above)}, {"gather_pipe", number(o.gather_pipe)}, {"poll_loops", flag(o.poll_loops)}, {"enter_hook", flag(o.enter_hook)},
        {"ordered_memory", flag(o.ordered_memory)}, {"hardware_fences", flag(o.hardware_fences)},
        {"host_functions", addresses(o.host_functions)}, {"flat_functions", addresses(o.flat_functions)}, {"save_context", addresses(o.save_context)}, {"restore_context", addresses(o.restore_context)},
        {"restgpr_14", number(o.restgpr_14)}, {"savegpr_14", number(o.savegpr_14)}, {"restfpr_14", number(o.restfpr_14)}, {"savefpr_14", number(o.savefpr_14)}, {"restvr_20", number(o.restvr_20)}, {"savevr_20", number(o.savevr_20)},
        {"static_gqr", flag(o.static_gqr)}, {"fused_madd", flag(o.fused_madd)}, {"exact_estimates", flag(o.exact_estimates)}, {"exact_single", flag(o.exact_single)}, {"skip_flush_mode", flag(o.skip_flush_mode)},
        {"volatile_as_local", flag(o.volatile_as_local)}, {"non_volatile_as_local", flag(o.non_volatile_as_local)}, {"cr_as_local", flag(o.cr_as_local)}, {"xer_as_local", flag(o.xer_as_local)},
        {"ctr_as_local", flag(o.ctr_as_local)}, {"elide_return_lr", flag(o.elide_return_lr)},
        {"gqr", [&](const toml::node& n) {
            const toml::array* list = n.as_array();
            if (!list || list->size() != 8) return false;
            for (size_t i = 0; i < 8; ++i) if (!read_number((*list)[i], o.gqr[i])) return false;
            return true;
        }},
    };
    const toml::table& all = parsed.table();
    std::string what;
    for (const auto& [key, node] : all) {
        const std::string name(key.str());
        if (name != "main" && name != "function" && name != "switch") return give("unknown table " + name);
        if (name == "main" ? !node.is_table() : !node.is_array_of_tables()) return give(name == "main" ? "[main] is a table" : "[[" + name + "]] has two brackets: there may be several");
    }
    if (const toml::table* main = all["main"].as_table()) if (!read_table(*main, keys, "[main]", what)) return give(what);
    if (o.program.empty() || o.out.empty()) return give("[main] needs program and out");
    if (o.files == 0) return give("files must be 1 or more");
    // [[function]] address; size: what the analysis must take as given; flat; entries: places inside a flat one that something enters
    if (const toml::array* list = all["function"].as_array())
        for (const toml::node& n : *list) {
            constexpr uint32_t kNone = 0xFFFFFFFF;
            uint32_t address = kNone, size = 0;
            bool flat = false;
            std::set<uint32_t> entries;
            if (!read_table(*n.as_table(), {{"address", number(address)}, {"size", number(size)}, {"flat", flag(flat)}, {"entries", addresses(entries)}}, "[[function]]", what)) return give(what);
            if (address == kNone || (!size && !flat && entries.empty())) return give("[[function]] needs address, and size, flat or entries");
            if (size) o.functions[address] = size;
            if (flat || !entries.empty()) o.flat_functions.insert(address);
            if (!entries.empty()) o.entries[address] = std::move(entries);
        }
    // [[switch]] at, reg (absent: the address in CTR), labels
    if (const toml::array* list = all["switch"].as_array())
        for (const toml::node& n : *list) {
            JumpTable table;
            const Reader labels = [&table](const toml::node& l) {
                const toml::array* places = l.as_array();
                if (!places) return false;
                for (const toml::node& p : *places) { uint32_t v = 0; if (!read_number(p, v)) return false; table.labels.push_back(v); }
                return true;
            };
            if (!read_table(*n.as_table(), {{"at", number(table.at)}, {"reg", number(table.reg)}, {"labels", labels}}, "[[switch]]", what)) return give(what);
            if (!table.at || table.labels.empty()) return give("[[switch]] needs at and labels");
            o.jump_tables[table.at] = std::move(table);
        }
    return true;
}

}  // namespace nue::legacy::ppc::tool
