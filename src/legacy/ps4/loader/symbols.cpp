// Symbols and relocations (parts.hpp). A symbol's name is "NID#L#M": 11 characters made from the real name (nue_legacy/ps4/bridge/nid.hpp), then the numbers of a library
// and of a module, in digits of base 64.
#include "parts.hpp"

#include <map>
#include <string_view>
#include <utility>

namespace nue::legacy::ps4::loader {
namespace {

bool number(std::string_view digits, uint16_t& out) {
    constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";
    if (digits.empty() || digits.size() > 3) return false;
    uint32_t v = 0;
    for (const char d : digits) {
        const size_t at = kDigits.find(d);
        if (at == kDigits.npos) return false;
        v = v << 6 | uint32_t(at);
    }
    out = uint16_t(v);
    return v <= 0xFFFF;
}

// Names by number. A number that two entries have belongs to the first.
struct Names {
    std::map<uint16_t, const std::string*> names;
    void add(const std::vector<NamedId>& list) { for (const NamedId& n : list) names.emplace(n.id, &n.name); }
    const std::string* find(std::string_view digits) const {
        uint16_t id = 0;
        if (!number(digits, id)) return nullptr;
        const auto i = names.find(id);
        return i == names.end() ? nullptr : i->second;
    }
};

}  // namespace

bool read_symbols(const Container& c, const Tables& tables, ModuleFile& m, std::string& error) {
    Names modules, imported, exported;
    modules.add(tables.own);
    modules.add(m.modules);
    imported.add(m.libraries);
    imported.add(m.exported_libraries);
    exported.add(m.exported_libraries);
    exported.add(m.libraries);
    const Bytes table = tables.data.part(tables.symbols.offset, tables.symbols.there ? tables.symbols.bytes : 0);
    m.symbols.reserve(table.data.size() / sizeof(FileSymbol) + 1);
    std::string name;
    FileSymbol f;
    for (uint64_t i = 0; table.read(i * sizeof f, f); ++i) {
        Symbol s;
        s.value = f.value;
        s.size = f.size;
        s.type = f.info & 15;
        s.binding = f.info >> 4;
        s.defined = f.section != 0;
        if (f.name) {
            if (!tables.text(f.name, name)) return fail(error, c.name, "the name of symbol %llu (string 0x%x) is outside its strings", ull(i), f.name);
            const std::string_view whole = name;
            const size_t first = whole.find('#');
            s.nid = whole.substr(0, first);
            if (first != whole.npos) {
                const size_t second = whole.find('#', first + 1);
                const std::string* library = second == whole.npos ? nullptr : (s.defined ? exported : imported).find(whole.substr(first + 1, second - first - 1));
                const std::string* module = second == whole.npos ? nullptr : modules.find(whole.substr(second + 1));
                if (!s.defined && !(library && module)) return fail(error, c.name, "the import %s is of a library or a module that the file does not name", name.c_str());
                if (library) s.library = *library;
                if (module) s.module = *module;
            }
        }
        m.symbols.push_back(std::move(s));
    }
    if (m.symbols.empty()) m.symbols.emplace_back();   // relocations without a symbol name number 0
    return true;
}

bool read_relocations(const Container& c, const Tables& tables, ModuleFile& m, std::string& error) {
    m.relocations.reserve(static_cast<size_t>((tables.relocations.bytes + tables.jump_relocations.bytes) / sizeof(FileRelocation)));
    for (const Table* which : {&tables.relocations, &tables.jump_relocations}) {
        if (!which->there) continue;
        const Bytes table = tables.data.part(which->offset, which->bytes);
        FileRelocation f;
        for (uint64_t i = 0; table.read(i * sizeof f, f); ++i) {
            if (f.symbol >= m.symbols.size())
                return fail(error, c.name, "%s %llu names symbol %u of %zu", which == &tables.relocations ? "relocation" : "jump slot", ull(i), f.symbol, m.symbols.size());
            m.relocations.push_back({f.offset, f.type, f.symbol, f.addend});
        }
    }
    return true;
}

}  // namespace nue::legacy::ps4::loader
