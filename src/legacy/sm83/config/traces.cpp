#include "config/traces.hpp"

#include "nue_legacy/sm83/trace.hpp"

#include <fstream>
#include <iterator>

namespace nue::legacy::sm83::recomp {

bool read_traces(Config* config, std::string* error) {
    if (config->traces.empty()) return true;
    Trace all;
    for (const std::string& path : config->traces) {
        std::ifstream f(path, std::ios::binary);
        if (!f) { *error = "cannot open the trace " + path; return false; }
        const std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        std::string wrong;
        if (!all.read(text, &wrong)) { *error = path + ": " + wrong; return false; }
    }
    for (const TracePlace& p : all.places()) config->entries.push_back({at(p.bank, p.address), {}, EntryFrom::trace});
    for (const TraceRun& r : all.runs()) {
        RamCode code;
        code.address = r.address;
        code.bytes = r.bytes;
        for (size_t k = 0; k < r.changed.size(); ++k) if (r.changed[k]) code.changes.insert(uint16_t(k));
        config->ram_code.push_back(std::move(code));               // bank 0, any: its bytes say which it is
    }
    return true;
}

}  // namespace nue::legacy::sm83::recomp
