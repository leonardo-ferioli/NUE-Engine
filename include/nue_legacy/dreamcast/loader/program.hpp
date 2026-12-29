// From a disc to a program: the boot file, a flat image that runs at 0x8C010000; the description of a program that nue_sh_recomp translates (sh::Program, .nshp); and, when the translated program starts, the bytes
// of the disc in the guest's memory, compared with those that the translation was made from.
//
// What needs the disc's file system (read_boot_file, make_program with a disc, load with a disc) uses disc::FileSystem.
#pragma once

#include "nue_legacy/dreamcast/loader/boot_info.hpp"
#include "nue_legacy/dreamcast/loader/disc.hpp"
#include "nue_legacy/sh/module.hpp"
#include "nue_legacy/sh/program.hpp"

#include <optional>

namespace nue::legacy::dreamcast {

// ---------------------------------------------------------------------------------------------------- the boot file
// The boot ROM reads the boot file of a CD, not of a GD-ROM, in another order than it lies there: pieces of 32 bytes, put in their places by a generator that begins with the file's size. Tools that make CDs for the
// console scramble the file so that this makes it whole. unscramble() is what the ROM does.
std::vector<uint8_t> unscramble(const std::vector<uint8_t>& stored);

enum class BootOrder : uint8_t {
    by_disc,                                                       // as the ROM: unscrambled when it comes from a CD. Images of CDs made from a GD-ROM exist whose file was never scrambled, which the console would not
                                                                   // run: when the program's own literals show plainly that it is whole as it lies there, it is left alone, and the log says so
    scrambled, whole,                                              // as said
};

struct BootFile {
    BootInfo info;
    std::string name;                                              // as the disc spells it
    std::vector<uint8_t> bytes;                                    // in the order in which they run
    uint64_t hash = 0;                                             // sh::code_hash of all of them: what a project knows its disc by
    bool was_scrambled = false;
};
// The part of it that needs no file system: orders the bytes and hashes them. `cd`: they come from a disc that is no GD-ROM.
void finish_boot_file(std::vector<uint8_t> stored, bool cd, BootOrder order, BootFile* out);
// False with a message: no description, a Windows CE disc, no such file.
bool read_boot_file(GdDisc& disc, BootFile* out, std::string* error = nullptr, BootOrder order = BootOrder::by_disc);

// ---------------------------------------------------------------------------------------------------- the program for nue_sh_recomp
// A file that the game loads while it runs and that has code in it. Nothing on the disc says where to: the project does.
struct ProgramFile {
    std::string name;                                              // its path on the disc
    uint32_t address = 0;                                          // where the game loads it, in any view of main memory
    std::string section;                                           // its name in the program; empty: the file's, without folders
    uint32_t offset = 0, size = 0;                                 // the part of the file that is loaded there; size 0: to its end
    bool code = true;
    bool resident = false;                                         // it is there before the program can call it, and stays (sh::CodeSection::resident)
};
struct ProgramOptions {
    std::string name;                                              // empty: the title on the disc
    BootOrder order = BootOrder::by_disc;
    std::vector<ProgramFile> files;
};
// The boot file as one resident section at 0x8C010000 with its entry there, then the files of the project. Nothing with a message.
std::optional<sh::Program> make_program(GdDisc& disc, const ProgramOptions& options = {}, std::string* error = nullptr);
// The same from bytes in hand.
sh::Program make_program(const std::string& name, const std::string& boot_name, std::vector<uint8_t> boot_file);
// Adds a section: `contents` is the whole file. False with a message when the part does not exist, or does not fit in main memory, or its name is taken.
bool add_file(sh::Program* program, const ProgramFile& file, const std::vector<uint8_t>& contents, std::string* error = nullptr);

// ---------------------------------------------------------------------------------------------------- at run time
// What the program in the boot file is compared with before it is copied: a translation of another file would run on the wrong data.
struct LoadCheck {
    uint64_t hash = 0;                                             // BootFile::hash; 0: not compared
    const sh::CodeModule* module = nullptr;                        // the translation: the code of its resident sections, as far as they lie in the boot file, must be there
    BootOrder order = BootOrder::by_disc;
};
struct Loaded { uint32_t entry = 0, bytes = 0; uint64_t hash = 0; BootInfo info; };      // `bytes`: of the boot file
// `memory`: the 16 MiB of main memory (its first byte is 0x8C000000). The first 16 sectors of the boot area go to 0x8C008000, the boot file to 0x8C010000; the rest is left as it is, and all of it when something is
// wrong. Whoever has recompiled code registered already tells the bridge that code was written (Bus::wrote_code).
bool load(GdDisc& disc, uint8_t* memory, const LoadCheck& check = {}, Loaded* out = nullptr, std::string* error = nullptr);
bool load(GdDisc& disc, const BootFile& file, uint8_t* memory, const LoadCheck& check = {}, Loaded* out = nullptr, std::string* error = nullptr);       // the file read before
// The resident sections of a program, without a disc.
bool load(const sh::Program& program, uint8_t* memory, std::string* error = nullptr);

}  // namespace nue::legacy::dreamcast
