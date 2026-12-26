// The configuration file. README.md lists the keys; an unknown one is an error, because a misspelt option that does nothing costs an afternoon.
#include "recomp/unit.hpp"

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <functional>

namespace nue::legacy::ppc::tool {
namespace {
using Reader = std::function<bool(const toml::node&)>;

Reader flag(bool& to) { return [&to](const toml::node& n) { if (const auto v = n.value<bool>()) { to = *v; return true; } return false; }; }
Reader number(uint32_t& to) { return [&to](const toml::node& n) { if (const auto v = n.value<int64_t>()) { to = uint32_t(*v); return true; } return false; }; }
Reader addresses(std::set<uint32_t>& to) {
    return [&to](const toml::node& n) {
        const toml::array* list = n.as_array();
        if (!list) return false;
        for (const toml::node& e : *list) { const auto v = e.value<int64_t>(); if (!v) return false; to.insert(uint32_t(*v)); }
        return true;
    };
}
}  // namespace

bool read_options(const std::filesystem::path& path, Options& o, std::string* error) {
    const auto give = [&](const std::string& what) { if (error) *error = path.string() + ": " + what; return false; };
    toml::parse_result parsed = toml::parse_file(path.string());
    if (!parsed) return give(std::string(parsed.error().description()));
    const std::filesystem::path folder = path.parent_path();
    const auto file = [&](std::filesystem::path& to) -> Reader { return [&to, folder](const toml::node& n) { if (const auto v = n.value<std::string>()) { to = folder / *v; return true; } return false; }; };
    const std::map<std::string, Reader, std::less<>> keys = {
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
            for (size_t i = 0; i < 8; ++i) { const auto v = (*list)[i].value<int64_t>(); if (!v) return false; o.gqr[i] = uint32_t(*v); }
            return true;
        }},
    };
    if (const toml::table* main = parsed.table()["main"].as_table())
        for (const auto& [key, node] : *main) {
            const auto k = keys.find(key.str());
            if (k == keys.end()) return give("unknown option " + std::string(key.str()));
            if (!k->second(node)) return give("wrong kind of value for " + std::string(key.str()));
        }
    if (o.program.empty() || o.out.empty()) return give("[main] needs program and out");
    if (o.files == 0) return give("files must be 1 or more");
    // [[function]] address, size        [[switch]] at, reg (absent: the address in CTR), labels
    if (const toml::array* list = parsed.table()["function"].as_array())
        for (const toml::node& n : *list) {
            const toml::table* t = n.as_table();
            const auto address = t ? (*t)["address"].value<int64_t>() : std::nullopt, size = t ? (*t)["size"].value<int64_t>() : std::nullopt;
            if (!address || !size) return give("[[function]] needs address and size");
            o.functions[uint32_t(*address)] = uint32_t(*size);
        }
    if (const toml::array* list = parsed.table()["switch"].as_array())
        for (const toml::node& n : *list) {
            const toml::table* t = n.as_table();
            const auto at = t ? (*t)["at"].value<int64_t>() : std::nullopt;
            const toml::array* labels = t ? (*t)["labels"].as_array() : nullptr;
            if (!at || !labels) return give("[[switch]] needs at and labels");
            JumpTable table;
            table.at = uint32_t(*at);
            table.reg = uint32_t((*t)["reg"].value<int64_t>().value_or(32));
            for (const toml::node& l : *labels) if (const auto v = l.value<int64_t>()) table.labels.push_back(uint32_t(*v));
            o.jump_tables[table.at] = std::move(table);
        }
    return true;
}

}  // namespace nue::legacy::ppc::tool
