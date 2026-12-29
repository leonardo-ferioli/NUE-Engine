// What reads files of a disc: the boot file, and those that a project lists.
#include "nue_legacy/dreamcast/loader/program.hpp"

#include "nue_legacy/disc/iso9660.hpp"

#include <utility>

namespace nue::legacy::dreamcast {
namespace {

bool set(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

bool read_file(disc::FileSystem& files, const std::string& name, std::vector<uint8_t>* bytes, std::string* spelled, std::string* error) {
    disc::File file;
    if (!files.find(name, &file) || file.folder) return set(error, "the disc has no file " + name);
    bytes->clear();
    if (!files.read_all(name, bytes) || bytes->size() != file.size) return set(error, name + " cannot be read: the image is damaged or cut off");
    if (spelled) *spelled = file.name;
    return true;
}

bool read_boot(GdDisc& disc, disc::FileSystem& files, BootFile* out, std::string* error, BootOrder order) {
    BootFile file;
    if (!read_boot_info(disc, &file.info, error)) return false;
    if (file.info.windows_ce)
        return set(error, "this is a disc for Windows CE (" + file.info.title + "): its program is a system of its own with its libraries, which this layer does not have");
    if (file.info.boot_file.empty()) return set(error, "the disc's description names no boot file");
    std::vector<uint8_t> stored;
    if (!read_file(files, file.info.boot_file, &stored, &file.name, error)) return false;
    if (stored.empty()) return set(error, file.name + " is empty");
    finish_boot_file(std::move(stored), disc.kind() != GdDisc::Kind::gd_rom, order, &file);
    *out = std::move(file);
    return true;
}

}  // namespace

bool read_boot_file(GdDisc& disc, BootFile* out, std::string* error, BootOrder order) {
    const auto view = boot_view(disc);
    disc::FileSystem files;
    std::string wrong;
    BootInfo info;
    if (!read_boot_info(disc, &info, error)) return false;         // before the file system: of a disc that is none of these, this is the message that helps
    if (!files.mount(*view, &wrong)) return set(error, "the disc's file system cannot be read: " + wrong);
    return read_boot(disc, files, out, error, order);
}

std::optional<sh::Program> make_program(GdDisc& disc, const ProgramOptions& options, std::string* error) {
    BootFile boot;
    if (!read_boot_file(disc, &boot, error, options.order)) return std::nullopt;
    sh::Program program = make_program(options.name.empty() ? boot.info.title : options.name, boot.name, std::move(boot.bytes));
    if (options.files.empty()) return program;
    const auto view = boot_view(disc);
    disc::FileSystem files;
    std::string wrong;
    if (!files.mount(*view, &wrong)) { set(error, wrong); return std::nullopt; }
    for (const ProgramFile& file : options.files) {
        std::vector<uint8_t> contents;
        if (!read_file(files, file.name, &contents, nullptr, error) || !add_file(&program, file, contents, error)) return std::nullopt;
    }
    return program;
}

bool load(GdDisc& disc, uint8_t* memory, const LoadCheck& check, Loaded* out, std::string* error) {
    BootFile file;
    return read_boot_file(disc, &file, error, check.order) && load(disc, file, memory, check, out, error);
}

}  // namespace nue::legacy::dreamcast
