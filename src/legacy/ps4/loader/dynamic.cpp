// The dynamic table (parts.hpp). Two passes: where the tables are, then the entries that need the strings. A position is an offset into the file data of kDynlibData, an address
// is one of the image. Entries that say nothing NUE needs (hash table, flags, the start of the import slots, the original file name...) are passed over.
#include "parts.hpp"

#include <initializer_list>
#include <utility>

namespace nue::legacy::ps4::loader {
namespace {

// The tags of an ordinary ELF that the console knows too are those of sizes and kinds; its tables have tags of their own.
enum OrdinaryTag : int64_t {
    kJumpRelocationBytes = 2, kHash = 4, kStrings = 5, kSymbols = 6, kRelocations = 7, kRelocationBytes = 8, kRelocationEntry = 9, kStringBytes = 10, kSymbolEntry = 11,
    kPltRelocationType = 20, kJumpRelocations = 23,
};

struct Reader {
    const Container& c;
    ModuleFile& m;
    Tables& t;
    std::string& error;
    std::vector<DynamicEntry> entries;
    Table strings, hash;
    bool symbol_bytes_given = false;

    bool entries_of(const Segment& s) {
        const uint64_t at = c.locate(s.file_offset, s.file_bytes);
        if (at == kNowhere) return fail(error, c.name, "the file does not have all of its dynamic table");
        const Bytes table = c.file.part(at, s.file_bytes);
        DynamicEntry e;
        for (uint64_t i = 0; table.read(i, e) && e.tag != kTagNull; i += sizeof e) entries.push_back(e);
        return true;
    }

    static void place(Table& table, uint64_t offset) { table.offset = offset; table.there = true; }

    bool positions() {
        for (const DynamicEntry& e : entries) {
            switch (e.tag) {
            case kTagStrings: place(strings, e.value); break;
            case kTagStringBytes: case kStringBytes: strings.bytes = e.value; break;
            case kTagSymbols: place(t.symbols, e.value); break;
            case kTagSymbolBytes: t.symbols.bytes = e.value; symbol_bytes_given = true; break;
            case kTagHash: place(hash, e.value); break;
            case kTagHashBytes: hash.bytes = e.value; break;
            case kTagRelocations: place(t.relocations, e.value); break;
            case kTagRelocationBytes: case kRelocationBytes: t.relocations.bytes = e.value; break;
            case kTagJumpRelocations: place(t.jump_relocations, e.value); break;
            case kTagJumpRelocationBytes: case kJumpRelocationBytes: t.jump_relocations.bytes = e.value; break;
            case kTagRelocationEntry: case kRelocationEntry:
                if (e.value != sizeof(FileRelocation)) return fail(error, c.name, "relocations of %llu bytes, not %zu", ull(e.value), sizeof(FileRelocation));
                break;
            case kTagSymbolEntry: case kSymbolEntry:
                if (e.value != sizeof(FileSymbol)) return fail(error, c.name, "symbols of %llu bytes, not %zu", ull(e.value), sizeof(FileSymbol));
                break;
            case kTagPltRelocationType: case kPltRelocationType:
                if (e.value != uint64_t(kRelocations)) return fail(error, c.name, "relocations without addends (kind %llu), which the console does not have", ull(e.value));
                break;
            case kHash: case kStrings: case kSymbols: case kRelocations: case kJumpRelocations:
                return fail(error, c.name, "the tables of an ordinary ELF (tag %lld), not those of the console: it has not been converted", static_cast<long long>(e.tag));
            default: break;
            }
        }
        if (t.symbols.there && !symbol_bytes_given) {                          // the hash table counts them too
            uint32_t count = 0;
            if (!hash.there || !t.data.has(hash.offset, 8) || !t.data.read(hash.offset + 4, count)) return fail(error, c.name, "symbols, and nothing that says how many");
            t.symbols.bytes = uint64_t(count) * sizeof(FileSymbol);
        }
        const struct { const Table& table; const char* what; uint64_t each; } all[] = {
            {strings, "strings", 1}, {hash, "hash table", 4}, {t.symbols, "symbols", sizeof(FileSymbol)}, {t.relocations, "relocations", sizeof(FileRelocation)},
            {t.jump_relocations, "jump slots", sizeof(FileRelocation)},
        };
        for (const auto& [table, what, each] : all) {
            if (table.bytes && !table.there) return fail(error, c.name, "its dynamic table has the size of its %s and not their place", what);
            if (!table.there) continue;
            if (!t.data.has(table.offset, table.bytes)) return fail(error, c.name, "its %s (0x%llx bytes at 0x%llx) are outside its tables", what, ull(table.bytes), ull(table.offset));
            if (table.bytes % each) return fail(error, c.name, "its %s end in the middle of one", what);
        }
        if (strings.there) t.strings = t.data.part(strings.offset, strings.bytes);
        return true;
    }

    bool text(uint64_t offset, const char* what, std::string& out) {
        return t.text(offset, out) || fail(error, c.name, "the name of %s (string 0x%llx) is outside its strings", what, ull(offset));
    }
    bool named(const DynamicEntry& e, const char* what, std::vector<NamedId>& list) {
        NamedId n;
        if (!text(packed_name(e.value), what, n.name)) return false;
        n.version = packed_version(e.value);
        n.id = packed_id(e.value);
        list.push_back(std::move(n));
        return true;
    }
    bool code(uint64_t address, const char* what, uint64_t& out, bool& has) {
        const Segment* s = m.segment_at(address);
        has = s && (s->flags & kExecute);
        out = has ? address : 0;
        return has || !address || fail(error, c.name, "its %s function 0x%llx is not in its code", what, ull(address));     // 0 where there is no code: none
    }

    bool contents() {
        for (const DynamicEntry& e : entries) {
            std::string name;
            bool good = true;
            switch (e.tag) {
            case kTagNeeded: good = text(e.value, "a file it needs", name); m.needed.push_back(std::move(name)); break;
            case kTagInit: good = code(e.value, "start", m.init, m.has_init); break;
            case kTagFini: good = code(e.value, "stop", m.fini, m.has_fini); break;
            case kTagInitArray: m.init_array = e.value; break;
            case kTagInitArrayBytes: m.init_array_bytes = e.value; break;
            case kTagFiniArray: m.fini_array = e.value; break;
            case kTagFiniArrayBytes: m.fini_array_bytes = e.value; break;
            case kTagPreinitArray: m.preinit_array = e.value; break;
            case kTagPreinitArrayBytes: m.preinit_array_bytes = e.value; break;
            case kTagModuleInfo: good = named(e, "this module", t.own); break;
            case kTagNeededModule: good = named(e, "a module it needs", m.modules); break;
            case kTagImportLibrary: good = named(e, "a library it needs", m.libraries); break;
            case kTagExportLibrary: good = named(e, "a library it has", m.exported_libraries); break;
            case kTagFingerprint:
                if (!t.data.has(e.value, sizeof m.fingerprint)) return fail(error, c.name, "its fingerprint is outside its tables");
                std::memcpy(m.fingerprint, t.data.data.data() + e.value, sizeof m.fingerprint);
                break;
            default: break;
            }
            if (!good) return false;
        }
        if (!t.own.empty()) { m.name = t.own.front().name; m.version = t.own.front().version; }
        const struct { uint64_t at, bytes; const char* what; } arrays[] = {
            {m.init_array, m.init_array_bytes, "constructors"}, {m.fini_array, m.fini_array_bytes, "destructors"}, {m.preinit_array, m.preinit_array_bytes, "first constructors"}};
        for (const auto& a : arrays)
            if (a.bytes && (a.bytes % 8 || !m.segment_at(a.at, a.bytes))) return fail(error, c.name, "its table of %s, 0x%llx bytes at 0x%llx, is not in the image", a.what, ull(a.bytes), ull(a.at));
        return true;
    }

    bool attribute(const DynamicEntry& e, std::initializer_list<std::vector<NamedId>*> lists, const char* what) {
        for (auto* list : lists) for (NamedId& n : *list) if (n.id == packed_id(e.value)) { n.attributes = uint16_t(e.value); return true; }
        return fail(error, c.name, "attributes for the %s number %u, which it does not name", what, unsigned(packed_id(e.value)));
    }
    bool attributes() {
        for (const DynamicEntry& e : entries) {
            if (e.tag == kTagModuleAttributes && !attribute(e, {&t.own, &m.modules}, "module")) return false;
            if (e.tag == kTagImportLibraryAttributes && !attribute(e, {&m.libraries, &m.exported_libraries}, "library")) return false;      // one row of numbers for both
            if (e.tag == kTagExportLibraryAttributes && !attribute(e, {&m.exported_libraries, &m.libraries}, "library")) return false;
        }
        if (!t.own.empty()) m.attributes = t.own.front().attributes;
        return true;
    }
};

}  // namespace

bool Tables::text(uint64_t offset, std::string& out) const {
    const auto s = strings.data;
    if (offset >= s.size()) return false;
    const auto* begin = reinterpret_cast<const char*>(s.data()) + offset;
    const auto* end = static_cast<const char*>(std::memchr(begin, 0, s.size() - static_cast<size_t>(offset)));
    if (!end) return false;
    out.assign(begin, end);
    return true;
}

bool read_dynamic(const Container& c, ModuleFile& m, Tables& tables, std::string& error) {
    const Segment *dynamic = nullptr, *data = nullptr;
    for (const Segment& s : m.segments) {
        if (s.type == kDynamic && s.file_bytes) dynamic = &s;
        if (s.type == kDynlibData && s.file_bytes) data = &s;
    }
    if (!dynamic) return true;                         // a program linked at its place that imports nothing
    if (!data) return fail(error, c.name, "a dynamic table, and not the tables it speaks of");
    const uint64_t at = c.locate(data->file_offset, data->file_bytes);
    if (at == kNowhere) return fail(error, c.name, "the file does not have all of its strings, symbols and relocations");
    tables.data = c.file.part(at, data->file_bytes);
    Reader r{c, m, tables, error, {}, {}, {}};
    return r.entries_of(*dynamic) && r.positions() && r.contents() && r.attributes();
}

}  // namespace nue::legacy::ps4::loader
