// nue_ps1_program: from a disc, or an executable of one, to the program descriptions that nue_mips_recomp reads.
//
//   nue_ps1_program <disc or exe> [--overlay name=FILE,offset,size,address,key ...] <out.nmp>
//
// <disc> is whatever nue_legacy_disc opens (.cue, .bin, .iso, .ccd, a folder with the files); its program is the one that SYSTEM.CNF names. Each overlay becomes a program of its own, <name>.nmp beside <out.nmp>,
// to be recompiled with a configuration of its own and given to Machine::add_overlays. FILE is looked for on the disc, then on this machine: a project that unpacks a game's archives gives the result.
#include "nue_legacy/ps1/loader/boot.hpp"
#include "nue_legacy/ps1/loader/exe.hpp"
#include "nue_legacy/ps1/loader/overlay.hpp"

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace nue::legacy;

namespace {
int fail(const std::string& text) {
    std::fprintf(stderr, "ERROR: %s\n", text.c_str());
    return 1;
}
int usage() {
    std::fprintf(stderr, "nue_ps1_program <disc or exe> [--overlay name=FILE,offset,size,address,key ...] <out.nmp>\n"
                         "  FILE     a file of the disc, or of this machine\n"
                         "  size     in bytes; 0: to the end of FILE\n"
                         "  address  where the game puts it\n"
                         "  key      a number of your own\n");
    return 2;
}

bool read_file(const std::string& path, std::vector<uint8_t>* out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out->clear();
    uint8_t block[65536];
    size_t n;
    while ((n = std::fread(block, 1, sizeof block, f)) > 0) out->insert(out->end(), block, block + n);
    const bool whole = !std::ferror(f);
    std::fclose(f);
    return whole;
}
// Only the first bytes: a disc image has hundreds of megabytes.
bool is_exe(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");                           // a folder does not open, or opens and does not read
    if (!f) return false;
    char magic[7];
    const bool yes = std::fread(magic, 1, sizeof magic, f) == sizeof magic && !std::memcmp(magic, "PS-X EX", sizeof magic);
    std::fclose(f);
    return yes;
}
std::string name_of(const std::string& path) {                               // "DATA/SLUS_123.45;1" -> "SLUS_123.45"
    const size_t slash = path.find_last_of("/\\");
    const std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    return file.substr(0, file.find(';'));
}
std::string folder_of(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}
}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> paths;
    std::vector<ps1::Overlay> overlays;
    std::string error;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--overlay") {
            if (++i == argc) return usage();
            ps1::Overlay o;
            if (!ps1::parse_overlay(argv[i], &o, &error)) return fail(error);
            for (const ps1::Overlay& other : overlays) if (other.name == o.name) return fail("two overlays are called " + o.name);
            overlays.push_back(std::move(o));
        } else if (a.size() > 1 && a[0] == '-') {
            return usage();
        } else {
            paths.push_back(a);
        }
    }
    if (paths.size() != 2) return usage();
    const std::string &from = paths[0], &to = paths[1];

    std::unique_ptr<disc::Disc> image;
    disc::FileSystem files;
    std::string name;
    std::vector<uint8_t> bytes;
    if (is_exe(from)) {
        if (!read_file(from, &bytes)) return fail("cannot read " + from);
        name = name_of(from);
    } else {
        image = disc::open(from, &error);
        if (!image) return fail(error);                                          // it begins with the path
        if (!files.mount(*image, &error)) return fail(from + ": " + error);
        ps1::BootFile boot;
        if (!ps1::read_boot_file(files, &boot, &error)) return fail(from + ": " + error);
        name = name_of(boot.path);
        bytes = std::move(boot.bytes);
        std::printf("%s: threads %u, events %u, stack %08X%s%s\n", boot.path.c_str(), boot.cnf.threads, boot.cnf.events, boot.cnf.stack, boot.cnf.argument.empty() ? "" : ", argument ", boot.cnf.argument.c_str());
    }
    ps1::Exe exe;
    if (!ps1::parse_exe(bytes, &exe, &error)) return fail(name + ": " + error);
    if (!ps1::program_from_exe(exe, name).save_file(to)) return fail("cannot write " + to);
    std::printf("%s: %08X to %08X, starts at %08X -> %s\n", name.c_str(), exe.address, exe.address + exe.size, exe.pc, to.c_str());

    for (const ps1::Overlay& o : overlays) {
        std::vector<uint8_t> source;
        const std::string path = ps1::disc_path(o.file);
        disc::File found;
        const bool on_disc = image && files.find(path, &found) && !found.folder;
        if (on_disc ? !files.read_all(path, &source) : !read_file(o.file, &source))
            return fail("the overlay " + o.name + ": cannot read " + o.file + (image && !on_disc ? ", neither on the disc nor on this machine" : ""));
        mips::Program p;
        if (!ps1::program_from_overlay(o, source, &p, &error)) return fail(error);
        const std::string path_out = folder_of(to) + o.name + ".nmp";
        if (path_out == to) return fail("the overlay " + o.name + " has the name of the program");
        if (!p.save_file(path_out)) return fail("cannot write " + path_out);
        std::printf("%s: %08X to %08X, key 0x%llX -> %s\n", o.name.c_str(), p.sections[0].address, p.sections[0].address + p.sections[0].size, static_cast<unsigned long long>(o.key), path_out.c_str());
    }
    return 0;
}
