// The files of the output: <name>.h, <name>.bank_NNN.cpp for each bank that has code, <name>.ram.cpp, <name>.program.cpp with the tables, and <name>.report.txt for people.
#include "emit/output.hpp"
#include "emit/emit_text.hpp"
#include "emit/files.hpp"
#include "emit/ram.hpp"

#include <filesystem>
#include <system_error>

namespace nue::legacy::sm83::recomp {

// The places of the hooks. One that lies outside of the ROM never runs; one where the analysis found nothing runs, but there is no translation of what it replaces, and most likely the address is wrong.
static std::set<Location> places_of_hooks(const Config& config, const Analysis& analysis, Problems& problems) {
    std::set<Location> places;
    for (const Hook& h : config.hooks) {
        if (h.where.offset() >= config.rom.size()) { problems.add(h.where, "the hook " + h.function + " is outside of the ROM"); continue; }
        if (!analysis.code.count(h.where)) problems.add(h.where, "no instruction was found where the hook " + h.function + " is; if there is one, name it in an [[entry]]");
        places.insert(h.where);
    }
    return places;
}

bool write_output(const Config& config, const Analysis& analysis, Problems& problems) {
    std::error_code ignored;
    std::filesystem::create_directories(config.output, ignored);   // what went wrong shows when the first file is written
    const std::string stem = config.output + "/" + config.name;
    const std::string start = std::string(kWritten) + "#include \"" + config.name + ".h\"\n#include \"nue_legacy/sm83/recomp.h\"\n";

    Output o{config, analysis, places_of_hooks(config, analysis, problems), {}};
    o.runs = split(analysis, config.prefix, o.hooked);
    if (!write_file(stem + ".h", header_text(o))) return false;

    std::map<unsigned, std::string> banks;                         // a bank that is seen in both windows has the functions of both in its file
    for (const Run& run : o.runs) banks.try_emplace(run.begin().bank, start).first->second += "\n" + emit_function(run, analysis, o.hooked);
    std::set<unsigned> written;
    for (const auto& [bank, text] : banks) {
        if (!write_file(bank_file(stem, bank), text)) return false;
        written.insert(bank);
    }
    remove_other_banks(stem, written);

    const RamFile ram = ram_file(config, analysis, start);
    return write_file(stem + ".ram.cpp", ram.text) && write_file(stem + ".program.cpp", program_text(o, ram)) && write_file(stem + ".report.txt", report_text(o, ram));
}

}  // namespace nue::legacy::sm83::recomp
