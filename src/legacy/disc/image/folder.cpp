// A folder with the files of a disc, as an image that is not there: the file system is written into memory, and the sectors behind it come from the files when they are read. The files get their sectors in the order of their
// paths, so the same folder is the same disc on every machine.
#include "image/forms.hpp"
#include "image/paths.hpp"
#include "iso9660/volume.hpp"

#include "nue/core.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iterator>

namespace nue::legacy::disc {
namespace {

constexpr int kDeepest = 32;                                       // folders in folders: more is a link that goes round
constexpr uint32_t kFileBuffer = 64 * 1024;

struct Found { std::string path, native, order; uint32_t size = 0; int64_t modified = 0; bool folder = false; };

// The way a record has a time: years from 1900, in Greenwich.
void write_date(int64_t unix_ms, uint8_t out[7]) {
    using namespace std::chrono;
    const sys_time<milliseconds> when{milliseconds(unix_ms)};
    const sys_days day = std::chrono::floor<days>(when);
    const year_month_day date(day);
    const hh_mm_ss<milliseconds> time(when - day);
    out[0] = uint8_t(std::clamp(int(date.year()) - 1900, 0, 255));
    out[1] = uint8_t(unsigned(date.month()));
    out[2] = uint8_t(unsigned(date.day()));
    out[3] = uint8_t(time.hours().count());
    out[4] = uint8_t(time.minutes().count());
    out[5] = uint8_t(time.seconds().count());
    out[6] = 0;
}

void collect(const std::string& native, const std::string& path, int depth, std::vector<Found>* out) {
    struct Entry { std::string name; bool folder; uint64_t size; int64_t modified; };
    std::vector<Entry> entries;
    const auto take = [](void* data, const nue_dir_entry* e) -> nue_bool {
        if (e->kind == NUE_ENTRY_FILE || e->kind == NUE_ENTRY_DIRECTORY) static_cast<std::vector<Entry>*>(data)->push_back({e->name, e->kind == NUE_ENTRY_DIRECTORY, e->size, e->modified_unix_ms});
        return NUE_TRUE;
    };
    if (NUE_FAILED(nue_vfs_list(native.c_str(), take, &entries))) nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "the folder %s cannot be read: it is empty on the disc", native.c_str());
    const std::string before = native.empty() || native.back() == '/' || native.back() == ':' ? native : native + "/";
    for (const Entry& e : entries) {
        if (e.name[0] == '.') {                                    // what file managers leave; no name on a disc begins like that
            nue_log_write(NUE_LOG_DEBUG, "disc", nullptr, 0, "%s%s is left out of the disc", before.c_str(), e.name.c_str());
            continue;
        }
        Found f;
        f.path = path + e.name;
        f.native = before + e.name;
        f.modified = e.modified;
        f.folder = e.folder;
        if (e.folder) {
            if (depth == kDeepest) {
                nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "%s lies in %d folders and is left out", f.native.c_str(), kDeepest);
                continue;
            }
            const std::string in = f.path + "/", from = f.native;
            f.path = in;
            out->push_back(std::move(f));
            collect(from, in, depth + 1, out);
            continue;
        }
        if (e.size > 0xFFFFFFFFu) {
            nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "%s has 4 GiB or more, which a record cannot say, and is left out", f.native.c_str());
            continue;
        }
        f.size = uint32_t(e.size);
        out->push_back(std::move(f));
    }
}

class FolderSource final : public Source {
public:
    FolderSource(Volume volume, std::vector<Found> files, uint32_t open_files) : head_(std::move(volume.head)), size_(uint64_t(volume.sectors) * kDataBytes), handles_(std::max(open_files, 1u)) {
        for (size_t i = 0; i < files.size(); ++i) if (volume.first[i] && files[i].size) files_.push_back({uint64_t(volume.first[i]) * kDataBytes, files[i].size, std::move(files[i].native)});
        std::sort(files_.begin(), files_.end(), [](const Placed& a, const Placed& b) { return a.begin < b.begin; });
    }
    uint64_t size() const override { return size_; }

protected:
    bool get(uint64_t offset, uint8_t* out, size_t bytes) override {
        while (bytes) {
            size_t part = 0;
            if (offset < head_.size()) {
                part = size_t(std::min<uint64_t>(bytes, head_.size() - offset));
                std::memcpy(out, head_.data() + size_t(offset), part);
            } else {
                const auto next = std::upper_bound(files_.begin(), files_.end(), offset, [](uint64_t wanted, const Placed& f) { return wanted < f.begin; });
                const Placed* const file = next == files_.begin() ? nullptr : &*std::prev(next);
                const uint64_t end = next == files_.end() ? size_ : next->begin;
                if (file && offset - file->begin < file->size) {
                    part = size_t(std::min<uint64_t>(bytes, file->size - (offset - file->begin)));
                    FileSource* const source = open_file(*file);
                    if (!source || !source->read(offset - file->begin, out, part)) return false;
                } else {                                           // the rest of a file's last sector
                    part = size_t(std::min<uint64_t>(bytes, end - offset));
                    std::memset(out, 0, part);
                }
            }
            offset += part;
            out += part;
            bytes -= part;
        }
        return true;
    }

private:
    struct Placed { uint64_t begin = 0; uint32_t size = 0; std::string native; };
    struct Handle { const Placed* of = nullptr; uint64_t used = 0; std::unique_ptr<FileSource> source; };

    FileSource* open_file(const Placed& file) {
        ++now_;
        Handle* oldest = &handles_[0];
        for (Handle& h : handles_) {
            if (h.of == &file) {
                h.used = now_;
                return h.source.get();
            }
            if (h.used < oldest->used) oldest = &h;
        }
        std::string error;
        std::unique_ptr<FileSource> source = FileSource::open(file.native, kFileBuffer, &error);
        if (source && source->size() != file.size) {
            source.reset();
            error = "its length is another one than when the disc was opened";
        }
        if (!source) {
            nue_log_write(NUE_LOG_ERROR, "disc", nullptr, 0, "%s: %s", file.native.c_str(), error.c_str());
            return nullptr;
        }
        oldest->of = &file;
        oldest->used = now_;
        oldest->source = std::move(source);
        return oldest->source.get();
    }

    std::vector<uint8_t> head_;
    uint64_t size_;
    std::vector<Placed> files_;
    std::vector<Handle> handles_;
    uint64_t now_ = 0;
};

// The name of the disc, with the letters that the standard has for it.
std::string volume_name(std::string path) {
    while (!path.empty() && (path.back() == '/' || path.back() == '\\')) path.pop_back();
    std::string name = upper(name_of(path)).substr(0, 32);
    for (char& c : name) if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')) c = '_';
    return name.empty() ? "DISC" : name;
}

}  // namespace

std::unique_ptr<Source> open_folder(const std::string& path, const OpenOptions& options, std::string* error) {
    std::vector<Found> files;
    collect(path, {}, 0, &files);
    if (std::none_of(files.begin(), files.end(), [](const Found& f) { return !f.folder; })) { *error = "the folder has no files"; return nullptr; }
    // By the names of the folders and files on the way, whatever their letters: a slash sorts before everything that a name can hold.
    for (Found& f : files) {
        f.order = upper(f.path);
        std::replace(f.order.begin(), f.order.end(), '/', '\1');
    }
    std::sort(files.begin(), files.end(), [](const Found& a, const Found& b) { return a.order != b.order ? a.order < b.order : a.path < b.path; });
    std::vector<VolumeFile> named(files.size());
    for (size_t i = 0; i < files.size(); ++i) {
        named[i].path = files[i].path;
        named[i].size = files[i].size;
        write_date(files[i].modified, named[i].date);
    }
    return std::make_unique<FolderSource>(make_volume(volume_name(path), named), std::move(files), options.open_files);
}

}  // namespace nue::legacy::disc
