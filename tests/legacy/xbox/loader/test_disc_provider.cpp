// A disc as a root of NUE's virtual file system: what the console's kernel does with SystemConfig::disc = "disc:", through nue_file_* and nue_vfs_* only.
#include "disc_builder.hpp"
#include "engine.hpp"
#include "legacy/xbox/xbe_builder.hpp"
#include "nue_legacy/xbox/loader/disc_provider.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"

#include <atomic>
#include <cstring>
#include <thread>

using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

namespace {
std::vector<uint8_t> title() {
    XbeBuilder x;
    x.section(".text", 0x11000, {0xC3}, kCode);
    std::vector<uint8_t> table(8);
    put32(table.data(), 0x80000031);
    x.section(".rdata", 0x12000, table, kPreload);
    x.entry = 0x11000;
    x.imports = 0x12000;
    return x.build();
}
DiscBuilder disc_of_title() {
    DiscBuilder d;
    d.file("default.xbe", title());
    d.file("Media/Track01.wma", pattern(100'000, 7));
    d.file("Media/Track02.wma", pattern(50'001, 8));
    d.file("Media/empty", {});
    d.folder("Media/none");
    return d;
}
std::vector<std::string> listed(const std::string& path, const char* pattern = nullptr) {
    std::vector<std::string> names;
    const auto add = [](void* p, const nue_dir_entry* e) -> nue_bool {
        static_cast<std::vector<std::string>*>(p)->push_back(std::string(e->name) + (e->kind == NUE_ENTRY_DIRECTORY ? "/" : " " + std::to_string(e->size)));
        return NUE_TRUE;
    };
    CHECK_EQ(pattern ? nue_vfs_glob(path.c_str(), pattern, add, &names) : nue_vfs_list(path.c_str(), add, &names), NUE_OK);
    std::sort(names.begin(), names.end());
    return names;
}
}  // namespace

TEST_CASE(a_title_from_an_image) {
    Engine engine;
    engine.folder.write("game.iso", disc_of_title().build());
    std::string error;
    const std::string image = engine.folder.file("game.iso");
    CHECK_EQ(mount_image("disc", image, &error), NUE_OK);
    CHECK_STR(error.c_str(), "");
    CHECK(nue_vfs_has_root("disc"));

    const std::vector<uint8_t> file = load("disc:default.xbe");
    CHECK(file == title());
    Xbe x;
    CHECK(parse(file, x) && x.entry == 0x11000 && x.imports == std::vector<uint32_t>{49});
    CHECK(load("disc:media\\TRACK01.WMA") == pattern(100'000, 7));                  // as titles write paths
    CHECK(listed("disc:") == (std::vector<std::string>{"Media/", "default.xbe " + std::to_string(file.size())}));
    CHECK(listed("disc:MEDIA") == (std::vector<std::string>{"Track01.wma 100000", "Track02.wma 50001", "empty 0", "none/"}));
    CHECK(listed("disc:Media", "track0?.*") == (std::vector<std::string>{"Track01.wma 100000", "Track02.wma 50001"}));
    CHECK(listed("disc:Media/none").empty());

    nue_stat st;
    NUE_STRUCT_INIT(&st);
    CHECK_EQ(nue_vfs_stat("disc:media/track02.wma", &st), NUE_OK);
    CHECK(st.kind == NUE_ENTRY_FILE && st.size == 50'001 && st.read_only);
    CHECK_EQ(st.modified_unix_ms, (126'000'000'000'000'000 - 116'444'736'000'000'000) / 10'000);
    CHECK_EQ(st.created_unix_ms, st.modified_unix_ms);
    CHECK_EQ(nue_vfs_stat("disc:media", &st), NUE_OK);
    CHECK(st.kind == NUE_ENTRY_DIRECTORY && st.size == 0);
    CHECK(!nue_vfs_exists("disc:media/track03.wma"));

    nue_file f = 0;
    CHECK_EQ(nue_file_open("disc:media", NUE_OPEN_READ, &f), NUE_ERR_ACCESS_DENIED);
    CHECK_EQ(nue_file_open("disc:nothing", NUE_OPEN_READ, &f), NUE_ERR_NOT_FOUND);
    CHECK_EQ(nue_file_open("disc:default.xbe", NUE_OPEN_READ | NUE_OPEN_WRITE, &f), NUE_ERR_ACCESS_DENIED);
    CHECK_EQ(nue_vfs_unmount("disc", image.c_str()), NUE_OK);
    CHECK(!nue_vfs_exists("disc:default.xbe"));
}

TEST_CASE(positions_and_ends) {
    Engine engine;
    engine.folder.write("game.iso", disc_of_title().build());
    CHECK_EQ(mount_image("disc", engine.folder.file("game.iso")), NUE_OK);
    const std::vector<uint8_t> whole = pattern(50'001, 8);
    nue_file f = 0;
    CHECK_EQ(nue_file_open("disc:Media/Track02.wma", NUE_OPEN_READ, &f), NUE_OK);
    uint64_t size = 0, position = 0;
    CHECK_EQ(nue_file_size(f, &size), NUE_OK);
    CHECK_EQ(size, 50'001u);
    std::vector<uint8_t> buffer(4096);
    size_t got = 0;
    CHECK_EQ(nue_file_seek(f, -1000, NUE_SEEK_END, &position), NUE_OK);
    CHECK_EQ(position, 49'001u);
    CHECK_EQ(nue_file_read(f, buffer.data(), buffer.size(), &got), NUE_OK_PARTIAL);     // and not the file behind it on the disc
    CHECK(got == 1000 && std::memcmp(buffer.data(), &whole[49'001], 1000) == 0);
    CHECK_EQ(nue_file_read(f, buffer.data(), 1, &got), NUE_ERR_END_OF_DATA);
    CHECK_EQ(nue_file_read_at(f, 2047, buffer.data(), 4096, &got), NUE_OK);
    CHECK(got == 4096 && std::memcmp(buffer.data(), &whole[2047], 4096) == 0);
    CHECK_EQ(nue_file_read_at(f, 50'001, buffer.data(), 1, &got), NUE_ERR_END_OF_DATA);

    nue_io_desc io;                                                                 // an overlapped read
    NUE_STRUCT_INIT(&io);
    io.file = f;
    io.offset = 30'000;
    io.buffer = buffer.data();
    io.size = 3000;
    nue_io_request request = 0;
    CHECK_EQ(nue_io_read_async(&io, &request), NUE_OK_PENDING);
    CHECK_EQ(nue_io_wait(request, -1, &got), NUE_OK);
    CHECK(got == 3000 && std::memcmp(buffer.data(), &whole[30'000], 3000) == 0);
    nue_io_release(request);
    CHECK_EQ(nue_file_close(f), NUE_OK);
}

// Music and a level at once, from threads with a file each and from threads that share one.
TEST_CASE(streams_from_several_threads) {
    Engine engine;
    engine.folder.write("game.iso", disc_of_title().build());
    CHECK_EQ(mount_image("disc", engine.folder.file("game.iso")), NUE_OK);
    const std::vector<uint8_t> first = pattern(100'000, 7), second = pattern(50'001, 8);
    nue_file shared = 0;
    CHECK_EQ(nue_file_open("disc:media/track02.wma", NUE_OPEN_READ, &shared), NUE_OK);
    std::atomic<unsigned> wrong{0};
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < 4; ++t) {
        threads.emplace_back([&] {
            nue_file f = 0;
            if (nue_file_open("disc:media/track01.wma", NUE_OPEN_READ, &f) != NUE_OK) { ++wrong; return; }
            std::vector<uint8_t> all, piece(1999);
            for (size_t got = 0; NUE_SUCCEEDED(nue_file_read(f, piece.data(), piece.size(), &got)); ) all.insert(all.end(), piece.begin(), piece.begin() + ptrdiff_t(got));
            if (all != first) ++wrong;
            nue_file_close(f);
        });
        threads.emplace_back([&, t] {
            uint32_t random = t + 100;
            std::vector<uint8_t> piece(3000);
            for (unsigned n = 0; n < 500; ++n) {
                random = random * 1664525 + 1013904223;
                const size_t offset = (random >> 8) % (second.size() - piece.size());
                size_t got = 0;
                if (nue_file_read_at(shared, offset, piece.data(), piece.size(), &got) != NUE_OK || std::memcmp(piece.data(), &second[offset], got) != 0) ++wrong;
            }
        });
    }
    for (std::thread& t : threads) t.join();
    CHECK_EQ(wrong.load(), 0u);
    CHECK_EQ(nue_file_close(shared), NUE_OK);
}

TEST_CASE(how_long_a_disc_lives) {
    DiscBuilder builder = disc_of_title();
    const MemoryImage image{builder.build(), kTitlePartition};                      // a dump of the whole disc
    std::atomic<bool> broken{false};
    std::weak_ptr<const Disc> watch;
    {
        Engine engine;
        {
            const auto disc = std::make_shared<Disc>();
            const ReadImage whole = image.reader();
            CHECK(Disc::open([&broken, whole](uint64_t offset, void* buffer, size_t bytes) { return !broken && whole(offset, buffer, bytes); }, image.size(), *disc));
            watch = disc;
            CHECK_EQ(mount_disc("disc", "memory", disc), NUE_OK);
            CHECK_EQ(mount_disc("disc", "memory", disc), NUE_ERR_ALREADY_EXISTS);
            CHECK_EQ(mount_disc("disc", "none", nullptr), NUE_ERR_INVALID_ARGUMENT);
        }
        CHECK(!watch.expired());
        nue_file f = 0;
        CHECK_EQ(nue_file_open("disc:media/track02.wma", NUE_OPEN_READ, &f), NUE_OK);
        CHECK_EQ(nue_vfs_unmount("disc", "memory"), NUE_OK);
        uint8_t byte = 0;
        size_t got = 0;
        CHECK_EQ(nue_file_read_at(f, 50'000, &byte, 1, &got), NUE_OK);              // an open file keeps the disc
        CHECK_EQ(byte, pattern(50'001, 8).back());
        broken = true;                                                              // the image is on a drive that was pulled out
        CHECK_EQ(nue_file_read_at(f, 0, &byte, 1, &got), NUE_ERR_IO);
        CHECK_EQ(got, 0u);
        CHECK(!watch.expired());
        CHECK_EQ(nue_file_close(f), NUE_OK);
        CHECK(watch.expired());

        broken = false;
        const auto disc = std::make_shared<Disc>();
        CHECK(Disc::open(image.reader(), image.size(), *disc));
        watch = disc;
        CHECK_EQ(mount_disc("disc", "memory", disc), NUE_OK);
        CHECK(load("disc:default.xbe") == title());
    }
    CHECK(watch.expired());                                                         // and nue_shutdown unmounts what is left
}

// A mod's folder over the disc, and the disc in a root that has a folder: roots stack.
TEST_CASE(over_and_under_folders) {
    Engine engine;
    engine.folder.write("data/game.iso", disc_of_title().build());
    engine.folder.write("data/default.xbe", {1, 2, 3});
    engine.folder.write("mods/media/TRACK01.wma", {4, 5, 6});
    CHECK_EQ(mount_image("disc", "data:game.iso"), NUE_OK);                         // the image itself in the virtual file system: where a phone has it
    const std::string mods = engine.folder.file("mods");
    nue_mount_desc m;
    NUE_STRUCT_INIT(&m);
    m.root = "disc";
    m.native_path = mods.c_str();
    m.flags = NUE_MOUNT_READ_ONLY;
    CHECK_EQ(nue_vfs_mount(&m), NUE_OK);
    CHECK(load("disc:Media/track01.wma") == (std::vector<uint8_t>{4, 5, 6}));
    CHECK(load("disc:Media/track02.wma") == pattern(50'001, 8));
    CHECK_EQ(mount_image("data", "data:game.iso", nullptr, NUE_MOUNT_APPEND), NUE_OK);
    CHECK(load("data:default.xbe") == (std::vector<uint8_t>{1, 2, 3}));             // the folder's
    CHECK(load("data:media/track02.wma") == pattern(50'001, 8));                    // only the disc has it
}

TEST_CASE(images_that_are_none) {
    Engine engine;
    engine.folder.write("text.iso", std::vector<uint8_t>(100'000, 'x'));
    std::vector<uint8_t> half = disc_of_title().build();
    half.resize(half.size() / 2);
    engine.folder.write("half.iso", half);
    std::string error;
    CHECK_EQ(mount_image("disc", engine.folder.file("text.iso"), &error), NUE_ERR_CORRUPT);
    CHECK(error.find("no volume of the Xbox") != std::string::npos);
    CHECK_EQ(mount_image("disc", engine.folder.file("half.iso"), &error), NUE_ERR_CORRUPT);
    CHECK(error.find("not whole") != std::string::npos);
    CHECK_EQ(mount_image("disc", engine.folder.file("missing.iso"), &error), NUE_ERR_NOT_FOUND);
    CHECK(error.find("missing.iso") != std::string::npos);
    engine.folder.write("good.iso", disc_of_title().build());
    CHECK_EQ(mount_image("not a root", engine.folder.file("good.iso"), &error), NUE_ERR_INVALID_ARGUMENT);
    CHECK(error.find("not a root") != std::string::npos);
    CHECK(!nue_vfs_has_root("disc"));
}

TEST_MAIN_BEGIN
    RUN(a_title_from_an_image);
    RUN(positions_and_ends);
    RUN(streams_from_several_threads);
    RUN(how_long_a_disc_lives);
    RUN(over_and_under_folders);
    RUN(images_that_are_none);
TEST_MAIN_END
