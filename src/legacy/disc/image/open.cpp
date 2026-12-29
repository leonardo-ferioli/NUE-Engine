#include "image/forms.hpp"
#include "image/paths.hpp"

#include "nue/core.h"

#include <utility>

namespace nue::legacy::disc {
namespace {

bool read_form(const std::string& path, const OpenOptions& options, Sheet* sheet, Subchannel* subchannel, std::string* error) {
    nue_stat stat;
    NUE_STRUCT_INIT(&stat);
    if (NUE_FAILED(nue_vfs_stat(path.c_str(), &stat))) { *error = "there is no such file or folder"; return false; }
    if (stat.kind == NUE_ENTRY_DIRECTORY) {
        std::shared_ptr<Source> folder = open_folder(path, options, error);
        return folder && read_flat(path, std::move(folder), sheet, subchannel, error);
    }
    const std::string extension = extension_of(path);
    if (extension == ".cue") {
        if (!read_cue(path, options, sheet, error)) return false;
        if (!subchannel->look_beside(path, options.read_ahead) && !sheet->files.empty()) subchannel->look_beside(sheet->files[0].name, options.read_ahead);
        return true;
    }
    if (extension == ".ccd") {
        if (!read_ccd(path, options, sheet, error)) return false;
        subchannel->look_beside(path, options.read_ahead);
        return true;
    }
    std::unique_ptr<Source> file = FileSource::open(path, options.read_ahead, error);
    if (!file) return false;
    if (file->size() == 0) { *error = "it is empty"; return false; }
    if (std::string other = name_other_form(*file); !other.empty()) { *error = "it is " + other; return false; }
    if (is_cso(*file)) {
        file = open_cso(std::move(file), options.cached_blocks, error);
        if (!file) return false;
    } else if (extension == ".cso" || extension == ".chd") {
        *error = "it ends with " + extension + " and is none: it is damaged, or something else";
        return false;
    } else if (extension != ".iso" && extension != ".bin" && extension != ".img") {
        *error = "it is no form of a disc that is read here, which are .iso, .bin, .img, .cue, .ccd, .cso and a folder with the files";
        return false;
    }
    if (!read_flat(path, std::move(file), sheet, subchannel, error)) return false;
    subchannel->look_beside(path, options.read_ahead);
    for (const char* form : {".cue", ".ccd"})
        if (const std::string beside = find_beside(folder_of(path), with_extension(name_of(path), form)); !beside.empty())
            nue_log_write(NUE_LOG_INFO, "disc", nullptr, 0, "%s is read as one track. Its tracks are in %s: open that one for them", path.c_str(), beside.c_str());
    return true;
}

}  // namespace

std::unique_ptr<Disc> open(const std::string& path, std::string* error, const OpenOptions& options) {
    Sheet sheet;
    Subchannel subchannel;
    std::string wrong;
    std::unique_ptr<Disc> disc;
    if (read_form(path, options, &sheet, &subchannel, &wrong)) disc = make_disc(std::move(sheet), std::move(subchannel), &wrong);
    if (!disc && error) *error = path + ": " + wrong;
    return disc;
}

std::unique_ptr<Disc> open(const std::string& path, std::string* error) { return open(path, error, OpenOptions{}); }

std::unique_ptr<Disc> from_memory(std::vector<uint8_t> image, uint32_t sector_bytes) {
    if ((sector_bytes != kDataBytes && sector_bytes != kRawBytes) || image.empty()) {
        nue_log_write(NUE_LOG_ERROR, "disc", nullptr, 0, "from_memory: %zu bytes in sectors of %u are no disc; a sector has 2048 or 2352", image.size(), unsigned(sector_bytes));
        return nullptr;
    }
    SheetTrack track;
    track.form.kept = track.form.stride = uint16_t(sector_bytes);
    if (sector_bytes == kRawBytes) {                               // the first sector says what the track is
        const bool data = image.size() >= kHeader && has_sync(image.data());
        track.form.kind = !data ? TrackKind::audio : (image[15] & 3) == 1 ? TrackKind::mode1 : TrackKind::mode2;
    }
    track.indexes.push_back({1, 0, 0});
    Sheet sheet;
    sheet.tracks.push_back(std::move(track));
    sheet.files.push_back({"the image in memory", std::make_shared<MemorySource>(std::move(image))});
    std::string error;
    std::unique_ptr<Disc> disc = make_disc(std::move(sheet), {}, &error);
    if (!disc) nue_log_write(NUE_LOG_ERROR, "disc", nullptr, 0, "from_memory: %s", error.c_str());
    return disc;
}

}  // namespace nue::legacy::disc
