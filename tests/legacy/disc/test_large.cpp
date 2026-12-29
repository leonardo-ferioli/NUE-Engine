// Images of more than 4 GiB, and images that are not files of the system: a provider of nue/storage.h makes them up, so that the test writes nothing of that size.
#include "disc_images.hpp"

#include "nue/storage.h"

#include <map>

using namespace disc_test;

namespace {

struct Region { uint64_t at; Bytes bytes; };
struct Synthetic { uint64_t size = 0; std::vector<Region> regions; };                            // zeros everywhere else
std::map<std::string, Synthetic>& files() { static std::map<std::string, Synthetic> all; return all; }

nue_result NUE_CALL get_stat(void*, const char* path, nue_stat* out) {
    if (!*path) { out->kind = NUE_ENTRY_DIRECTORY; return NUE_OK; }
    const auto file = files().find(path);
    if (file == files().end()) return NUE_ERR_NOT_FOUND;
    out->kind = NUE_ENTRY_FILE;
    out->size = file->second.size;
    return NUE_OK;
}
nue_result NUE_CALL open_file(void*, const char* path, void** out, uint64_t* size) {
    const auto file = files().find(path);
    if (file == files().end()) return NUE_ERR_NOT_FOUND;
    *out = &file->second;
    *size = file->second.size;
    return NUE_OK;
}
nue_result NUE_CALL read_file(void*, void* handle, uint64_t offset, void* buffer, size_t size, size_t* out_read) {
    const Synthetic& file = *static_cast<Synthetic*>(handle);
    size = offset < file.size ? size_t(std::min<uint64_t>(size, file.size - offset)) : 0;
    auto* const out = static_cast<uint8_t*>(buffer);
    std::fill(out, out + size, uint8_t(0));
    for (const Region& r : file.regions) {
        const uint64_t begin = std::max(offset, r.at), end = std::min(offset + size, r.at + r.bytes.size());
        if (begin < end) std::copy(r.bytes.begin() + std::ptrdiff_t(begin - r.at), r.bytes.begin() + std::ptrdiff_t(end - r.at), out + (begin - offset));
    }
    *out_read = size;
    return NUE_OK;
}
void NUE_CALL close_file(void*, void*) {}
nue_result NUE_CALL list_files(void*, const char*, nue_dir_callback callback, void* data) {
    for (const auto& [name, file] : files()) {
        nue_dir_entry entry;
        NUE_STRUCT_INIT(&entry);
        entry.name = name.c_str();
        entry.kind = NUE_ENTRY_FILE;
        entry.size = file.size;
        if (!callback(data, &entry)) break;
    }
    return NUE_OK;
}

void mount_discs() {
    nue_vfs_provider_ops ops;
    NUE_STRUCT_INIT(&ops);
    ops.stat = get_stat;
    ops.open = open_file;
    ops.read_at = read_file;
    ops.close = close_file;
    ops.list = list_files;
    CHECK(NUE_SUCCEEDED(nue_vfs_mount_provider("discs", "synthetic", &ops, nullptr, 0)));
}

constexpr uint32_t kFar = 2200000;                                 // the sector where Z.BIN is moved to: behind 4.5 GB in sectors of 2048 bytes

Bytes image_with_a_far_file() {
    Bytes image = Contents().image();
    for (uint8_t* r = image.data() + 22 * 2048; r[0]; r += r[0]) if (std::memcmp(r + 33, "Z.BIN;1", 7) == 0) set_both(r + 2, kFar, 4);
    set_both(image.data() + 16 * 2048 + 80, kFar + 2, 4);
    return image;
}
Bytes far_sectors() { Bytes b = noise(2049, 3); b.resize(2 * 2048, 0); return b; }               // Z.BIN

void check_far(disc::Disc& d) {
    CHECK_EQ(d.sectors(), kFar + 2);
    check_files(d);
    disc::FileSystem files;
    std::string path;
    CHECK(files.mount(d, nullptr) && files.at_sector(kFar + 1, &path) && same(path, "Z.BIN"));
    CHECK(data_of(d, kFar) == part(noise(2049, 3), 0, 2048));
}

}  // namespace

TEST_CASE(iso_of_more_than_4_gib) {
    files()["big.iso"] = {uint64_t(kFar + 2) * 2048, {{0, image_with_a_far_file()}, {uint64_t(kFar) * 2048, far_sectors()}}};
    if (const auto d = open_disc("discs:big.iso")) check_far(*d);
}

TEST_CASE(whole_sectors_of_more_than_4_gib) {
    files()["big.bin"] = {uint64_t(kFar + 2) * 2352, {{0, raw_image(image_with_a_far_file(), 2)}, {uint64_t(kFar) * 2352, raw_image(far_sectors(), 2, 150)}}};
    const std::string sheet = "FILE BIG.BIN BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n";
    files()["big.cue"] = {sheet.size(), {{0, Bytes(sheet.begin(), sheet.end())}}};
    for (const char* path : {"discs:big.bin", "discs:big.cue"}) if (const auto d = open_disc(path)) check_far(*d);
}

TEST_CASE(a_compressed_image_of_more_than_4_gib) {                 // the offsets of its index are shifted by three bits
    const Bytes image = Contents().image();
    const uint64_t behind = uint64_t(5) << 30;
    const uint32_t blocks = uint32_t(image.size() / 2048), before = 27;                           // DATA/A.BIN lies on both sides
    Bytes head = {'C', 'I', 'S', 'O'};
    add_little(head, 24, 4);
    add_little(head, image.size(), 8);
    add_little(head, 2048, 4);
    add_little(head, 1 | 3 << 8, 4);                               // version 1, shift 3
    const uint64_t first = 4096;
    for (uint32_t i = 0; i <= blocks; ++i) add_little(head, 0x80000000u | uint32_t((i < before ? first + uint64_t(i) * 2048 : behind + uint64_t(i - before) * 2048) >> 3), 4);
    files()["big.cso"] = {behind + uint64_t(blocks - before) * 2048, {{0, head}, {first, part(image, 0, before * 2048)}, {behind, part(image, before * 2048, image.size())}}};
    if (const auto d = open_disc("discs:big.cso")) {
        CHECK_EQ(d->sectors(), blocks);
        check_files(*d);
    }
}

TEST_CASE(names_beside_an_image) {                                 // in a root the letters of a name do not count either
    const Bytes raw = raw_image(Contents().image(), 2);
    files()["Game.bin"] = {raw.size(), {{0, raw}}};
    const Bytes sbi = {'S', 'B', 'I', 0, 0x00, 0x02, 0x05, 2, 0x11, 0x22, 0x33};
    files()["GAME.SBI"] = {sbi.size(), {{0, sbi}}};
    const auto d = open_disc("discs:Game.bin");
    if (!d) return;
    check_files(*d);
    uint8_t q[12];
    d->read_q(5, q);
    CHECK(q[3] == 0x11 && q[4] == 0x22 && q[5] == 0x33);
}

TEST_CASE(a_root_as_a_folder) {                                    // the files of a root are a disc too
    files().clear();
    files()["ONE.BIN"] = {3000, {{0, noise(3000, 1)}}};
    files()["TWO.BIN"] = {10, {{0, noise(10, 2)}}};
    Contents contents;
    contents.files = {{"ONE.BIN", noise(3000, 1)}, {"TWO.BIN", noise(10, 2)}};
    if (const auto d = open_disc("discs:")) check_files(*d, contents, "DISC");
}

TEST_MAIN_BEGIN
    mount_discs();
    RUN(iso_of_more_than_4_gib);
    RUN(whole_sectors_of_more_than_4_gib);
    RUN(a_compressed_image_of_more_than_4_gib);
    RUN(names_beside_an_image);
    RUN(a_root_as_a_folder);
TEST_MAIN_END
