// nue_sm83_walk: nue_sm83_recomp with the plain walk of emit_walk.hpp in the place of the analysis, linked with the tool's own main.cpp. guests.cmake translates the guests with it as long as analyse/ is not written; their
// configurations name everything that cannot be reached by a walk, so the code that comes out is the same.
#include "emit_walk.hpp"

namespace nue::legacy::sm83::recomp {

Analysis analyse(const Config& config, Problems& problems) {
    Analysis a;
    test::Open open;
    const auto named = [&](const Location& where, Found found, const char* what) {
        if (where.offset() >= config.rom.size()) problems.add(where, std::string(what) + " outside of the ROM");
        else if (!(test::instruction_at(config, where).flags & isa::kExists)) problems.add(where, std::string(what) + " that does not decode");
        else open.push_back({where, found});
    };
    named(at(0, 0x0100), Found::entry, "a start");
    for (unsigned v = 0x40; v <= 0x60; v += 8) named(at(0, uint16_t(v)), Found::entry, "an interrupt");
    for (const Entry& e : config.entries) {
        named(e.where, Found::configured, "an entry");
        if (!e.name.empty()) a.names[e.where] = e.name;
    }
    for (const Table& t : config.tables) {
        a.tables.push_back({t.where, t.entries});
        for (size_t n = 0; n < t.entries; ++n) {
            const size_t from = t.where.offset() + n * 2;
            if (from + 1 >= config.rom.size()) { problems.add(t.where, "a table outside of the ROM"); break; }
            const uint16_t to = uint16_t(config.rom[from] | config.rom[from + 1] << 8);
            named(at(uint16_t(to < 0x4000 ? 0 : t.target_bank >= 0 ? t.target_bank : t.where.bank), to), Found::table, "a table with a target");
        }
    }
    test::walk(config, a, std::move(open));
    return a;
}

// None of the guests asks for the file.
bool write_analysis(const std::string&, const Analysis&) { return false; }

}  // namespace nue::legacy::sm83::recomp
