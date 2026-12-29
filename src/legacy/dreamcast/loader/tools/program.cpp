// nue_dreamcast_program <disc> [<out.nshp> [<project.toml>]]
//
// Prints what a disc says about itself, and writes its program as nue_sh_recomp takes it: the boot file, and the files with code in them that the game loads later, which the project lists:
//
//   name = "game"                 # of the program; without it the title on the disc
//   boot = "whole"                # only when the boot file is not in the order that the disc's kind asks for: "whole" or "scrambled"
//   [[file]]
//   name = "DATA/STAGE1.BIN"      # its path on the disc
//   address = 0x8C400000          # where the game loads it
//   section = "stage1"            # its name in the program; without it the file's own
//   offset = 0                    # the part of the file that goes there: from here,
//   size = 0                      # so many bytes; 0: to the end
//   code = true
//   resident = false              # true: it is there before the program can call it, and nothing takes its place
#include "nue_legacy/dreamcast/loader/program.hpp"
#ifdef NUE_DREAMCAST_PROGRAM_CHD
#include "nue_legacy/dreamcast/loader/chd.hpp"
#endif

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <sstream>

using namespace nue::legacy;

namespace {

int fail(const std::string& message) {
    std::fprintf(stderr, "nue_dreamcast_program: %s\n", message.c_str());
    return 1;
}

// A key that nobody reads is a mistake in the project, not something to pass over.
bool only(const toml::table& table, std::initializer_list<const char*> known, const std::string& where, std::string* error) {
    for (const auto& [key, value] : table) {
        bool found = false;
        for (const char* k : known) found |= key.str() == k;
        if (found) continue;
        *error = where + " has a key that is not known: " + std::string(key.str());
        return false;
    }
    return true;
}
bool number(const toml::table& table, const char* key, uint32_t* out, const std::string& where, std::string* error) {
    if (!table.contains(key)) return true;
    const int64_t v = table[key].value_or<int64_t>(-1);
    if (v < 0 || v > int64_t(UINT32_MAX)) { *error = where + ": " + key + " is not a number of 32 bits"; return false; }
    *out = uint32_t(v);
    return true;
}

bool read_project(const std::string& path, dreamcast::ProgramOptions* out, std::string* error) {
    const toml::parse_result parsed = toml::parse_file(path);
    if (!parsed) {
        std::ostringstream text;
        text << parsed.error();
        *error = path + ": " + text.str();
        return false;
    }
    const toml::table& root = parsed.table();
    if (!only(root, {"name", "boot", "file"}, path, error)) return false;
    out->name = root["name"].value_or<std::string>("");
    const std::string boot = root["boot"].value_or<std::string>("");
    if (boot == "whole") out->order = dreamcast::BootOrder::whole;
    else if (boot == "scrambled") out->order = dreamcast::BootOrder::scrambled;
    else if (root.contains("boot")) { *error = path + ": boot is \"whole\" or \"scrambled\""; return false; }
    const toml::array* files = root["file"].as_array();
    if (root.contains("file") && !files) { *error = path + ": the files are a list, [[file]]"; return false; }
    if (files) for (const toml::node& node : *files) {
        const std::string where = path + ", file " + std::to_string(out->files.size() + 1);
        const toml::table* t = node.as_table();
        if (!t) { *error = where + " is not a table, [[file]]"; return false; }
        dreamcast::ProgramFile f;
        if (!only(*t, {"name", "address", "section", "offset", "size", "code", "resident"}, where, error)) return false;
        f.name = (*t)["name"].value_or<std::string>("");
        f.section = (*t)["section"].value_or<std::string>("");
        f.code = (*t)["code"].value_or(true);
        f.resident = (*t)["resident"].value_or(false);
        if (f.name.empty() || !t->contains("address")) { *error = where + " needs a name and an address"; return false; }
        if (!number(*t, "address", &f.address, where, error) || !number(*t, "offset", &f.offset, where, error) || !number(*t, "size", &f.size, where, error)) return false;
        out->files.push_back(std::move(f));
    }
    return true;
}

std::unique_ptr<dreamcast::GdDisc> open_any(const std::string& path, std::string* error) {
#ifdef NUE_DREAMCAST_PROGRAM_CHD
    const std::string end = path.size() > 4 ? path.substr(path.size() - 4) : std::string();
    if (end == ".chd" || end == ".CHD") {
        auto image = chd::Image::open(path, error);
        return image ? dreamcast::from_chd(std::shared_ptr<chd::Image>(std::move(image)), error) : nullptr;
    }
#endif
    return dreamcast::open_disc(path, error);
}

struct Named { uint32_t bit; const char* name; };
std::string names_of(uint32_t bits, std::initializer_list<Named> names) {
    std::string text;
    for (const Named& n : names) if (bits & n.bit) text += (text.empty() ? "" : ", ") + std::string(n.name);
    return text.empty() ? "nothing" : text;
}

void print_disc(dreamcast::GdDisc& disc) {
    using Kind = dreamcast::GdDisc::Kind;
    std::printf("Disc       %s, %u track(s)\n", disc.kind() == Kind::gd_rom ? "GD-ROM" : disc.kind() == Kind::cd_rom ? "CD-ROM" : "audio CD", unsigned(disc.tracks().size()));
    for (const dreamcast::GdTrack& t : disc.tracks())
        std::printf("  track %2u  %-5s  frames %6u to %6u%s\n", unsigned(t.number), t.control & 4 ? "data" : "audio", unsigned(t.first), unsigned(t.end), t.high_density && disc.kind() == Kind::gd_rom ? ", high density" : "");
}
void print_info(const dreamcast::BootInfo& info) {
    using namespace dreamcast;
    std::printf("Title      %s\n", info.title.c_str());
    std::printf("Company    %s\n", info.company.c_str());
    std::printf("Product    %s %s, %s\n", info.product.c_str(), info.version.c_str(), info.date.c_str());
    std::printf("Medium     %s, disc %u of %u%s\n", info.medium.c_str(), info.disc, info.discs, info.checksum_right ? "" : " (its checksum is wrong, which the console does not mind)");
    std::printf("Consoles   %s%s%s%s\n", info.japan ? "Japan " : "", info.usa ? "America " : "", info.europe ? "Europe " : "", info.areas.empty() ? "none" : "");
    std::printf("Needs      %s\n", names_of(info.peripherals, {{kNeedsStandard, "Start, A, B and directions"}, {kNeedsC, "C"}, {kNeedsD, "D"}, {kNeedsX, "X"}, {kNeedsY, "Y"}, {kNeedsZ, "Z"}, {kNeedsSecondDirections, "second directions"},
        {kNeedsLeftTrigger, "L"}, {kNeedsRightTrigger, "R"}, {kNeedsStickX, "stick, horizontal"}, {kNeedsStickY, "stick, vertical"}, {kNeedsSecondStickX, "second stick, horizontal"}, {kNeedsSecondStickY, "second stick, vertical"}}).c_str());
    std::printf("Supports   %s\n", names_of(info.peripherals, {{kSupportsVga, "VGA"}, {kSupportsMemory, "memory card"}, {kSupportsVibration, "vibration"}, {kSupportsMicrophone, "microphone"}, {kSupportsGun, "gun"},
        {kSupportsKeyboard, "keyboard"}, {kSupportsMouse, "mouse"}, {kSupportsOther, "other expansions"}}).c_str());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2 || argc > 4) {
        std::fprintf(stderr, "nue_dreamcast_program <disc: .gdi .cue .cdi .chd .iso .bin> [<out.nshp> [<project.toml>]]\nPrints what the disc says about itself and writes its program for nue_sh_recomp.\n");
        return 2;
    }
    std::string error;
    const auto disc = open_any(argv[1], &error);
    if (!disc) return fail(error);
    print_disc(*disc);
    dreamcast::BootInfo info;
    if (!dreamcast::read_boot_info(*disc, &info, &error)) return fail(error);
    print_info(info);

    dreamcast::ProgramOptions options;
    if (argc > 3 && !read_project(argv[3], &options, &error)) return fail(error);
    dreamcast::BootFile boot;
    if (!dreamcast::read_boot_file(*disc, &boot, &error, options.order)) return fail(error);
    std::printf("Boot file  %s, %u bytes%s, hash %016" PRIx64 "\n", boot.name.c_str(), unsigned(boot.bytes.size()), boot.was_scrambled ? ", scrambled on the disc" : "", boot.hash);
    if (argc < 3) return 0;

    const auto program = dreamcast::make_program(*disc, options, &error);
    if (!program) return fail(error);
    for (const sh::ProgramSection& s : program->sections)
        std::printf("Section    %-16s 0x%08X, %u bytes%s%s\n", s.name.c_str(), unsigned(s.address), unsigned(s.bytes.size()), s.code ? "" : ", data", s.resident ? ", resident" : "");
    if (!program->save_file(argv[2])) return fail(std::string("cannot write ") + argv[2]);
    std::printf("Written    %s\n", argv[2]);
    return 0;
}
