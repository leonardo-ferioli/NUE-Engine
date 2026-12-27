#include "nue_legacy/xbox/loader/disc_provider.hpp"

#include "nue/core.h"

#include <cstdint>

namespace nue::legacy::xbox::loader {
namespace {
using Held = std::shared_ptr<const Disc>;                           // the userdata points to one, which release() deletes
const Disc& disc_of(void* userdata) { return **static_cast<Held*>(userdata); }

int64_t unix_ms(uint64_t created) { return created && created <= uint64_t(INT64_MAX) ? (int64_t(created) - 116'444'736'000'000'000) / 10'000 : 0; }    // 0: not known

nue_result NUE_CALL provider_stat(void* userdata, const char* path, nue_stat* out) {
    const Disc& disc = disc_of(userdata);
    const DiscEntry* e = disc.find(path);
    if (!e) return NUE_ERR_NOT_FOUND;
    out->kind = e->directory() ? NUE_ENTRY_DIRECTORY : NUE_ENTRY_FILE;
    out->size = e->directory() ? 0 : e->size;
    out->modified_unix_ms = out->created_unix_ms = unix_ms(disc.created());
    out->read_only = NUE_TRUE;
    return NUE_OK;
}
nue_result NUE_CALL provider_open(void* userdata, const char* path, void** file, uint64_t* size) {
    const DiscEntry* e = disc_of(userdata).find(path);
    if (!e) return NUE_ERR_NOT_FOUND;
    if (e->directory()) return NUE_ERR_ACCESS_DENIED;               // what Windows says of a directory
    *file = const_cast<DiscEntry*>(e);                              // an open file keeps the disc, and the disc keeps its entries where they are
    *size = e->size;
    return NUE_OK;
}
nue_result NUE_CALL provider_read_at(void* userdata, void* file, uint64_t offset, void* buffer, size_t size, size_t* got) {
    return disc_of(userdata).read(*static_cast<const DiscEntry*>(file), offset, buffer, size, got) ? NUE_OK : NUE_ERR_IO;
}
void NUE_CALL provider_close(void*, void*) {}
nue_result NUE_CALL provider_list(void* userdata, const char* path, nue_dir_callback callback, void* callback_userdata) {
    const Disc& disc = disc_of(userdata);
    const DiscEntry* directory = disc.find(path);
    if (!directory || !directory->directory()) return NUE_ERR_NOT_FOUND;
    for (const DiscEntry& e : disc.list(*directory)) {
        nue_dir_entry entry;
        NUE_STRUCT_INIT(&entry);
        entry.name = e.name.c_str();
        entry.kind = e.directory() ? NUE_ENTRY_DIRECTORY : NUE_ENTRY_FILE;
        entry.size = e.directory() ? 0 : e.size;
        entry.modified_unix_ms = unix_ms(disc.created());
        if (!callback(callback_userdata, &entry)) break;
    }
    return NUE_OK;
}
void NUE_CALL provider_release(void* userdata) { delete static_cast<Held*>(userdata); }
}  // namespace

nue_result mount_disc(const char* root, const char* name, std::shared_ptr<const Disc> disc, nue_mount_flags flags) {
    if (!disc) return NUE_ERR_INVALID_ARGUMENT;
    nue_vfs_provider_ops ops;
    NUE_STRUCT_INIT(&ops);
    ops.stat = provider_stat;
    ops.open = provider_open;
    ops.read_at = provider_read_at;
    ops.close = provider_close;
    ops.list = provider_list;
    ops.release = provider_release;
    auto held = std::make_unique<Held>(std::move(disc));
    const nue_result result = nue_vfs_mount_provider(root, name, &ops, held.get(), flags);
    if (NUE_SUCCEEDED(result)) held.release();                      // the mount's now
    return result;
}

nue_result mount_image(const char* root, const std::string& image, std::string* error, nue_mount_flags flags) {
    if (!nue_vfs_exists(image.c_str())) {
        if (error) *error = "disc image: there is no " + image;
        return NUE_ERR_NOT_FOUND;
    }
    const auto disc = std::make_shared<Disc>();
    if (!Disc::open_file(image, *disc, error)) return NUE_ERR_CORRUPT;
    const nue_result result = mount_disc(root, image.c_str(), disc, flags);
    if (NUE_FAILED(result) && error) *error = std::string("disc image: cannot be mounted: ") + nue_get_last_error_message();
    return result;
}

}  // namespace nue::legacy::xbox::loader
