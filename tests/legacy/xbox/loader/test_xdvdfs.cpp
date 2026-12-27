// Discs made here, opened, searched and read: trees with both sides, tables of several sectors, a dump of a whole disc, several threads.
#include "code_page.hpp"
#include "disc_builder.hpp"
#include "nue_test.h"

#include <atomic>
#include <thread>

using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

static DiscBuilder sample() {
    DiscBuilder d;
    d.file("default.xbe", pattern(5000, 1));
    d.file("Media/Intro.xmv", pattern(3 * 2048, 2));
    d.file("Media/Cars/coupe.bin", pattern(2049, 3));
    d.file("Media/Cars/VAN.BIN", pattern(1, 4)).attributes = kDiscReadOnly | kDiscArchive;
    d.file("empty.dat", {});
    d.file("a.txt", pattern(7, 5));
    d.file("z.txt", pattern(70, 6));
    d.folder("saves");
    return d;
}
static std::vector<std::string> names(const Disc& disc, const DiscEntry& directory) {
    std::vector<std::string> v;
    for (const DiscEntry& e : disc.list(directory)) v.push_back(e.name);
    return v;
}

TEST_CASE(directories) {
    DiscBuilder d = sample();
    const MemoryImage image{d.build()};
    bool left = false, right = false;
    for (const auto& n : d.root.children) { left = left || n.left; right = right || n.right; }
    CHECK(left && right);                                                       // the tree has both sides
    Disc disc;
    std::string error;
    CHECK(Disc::open(image.reader(), image.size(), disc, &error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(disc.partition(), 0u);
    CHECK_EQ(disc.created(), d.created);
    CHECK(names(disc, disc.root()) == (std::vector<std::string>{"a.txt", "default.xbe", "empty.dat", "Media", "saves", "z.txt"}));
    CHECK_EQ(disc.all().size(), size_t(11));

    const DiscEntry* van = disc.find("media\\CARS\\van.bin");                   // no case, both separators
    CHECK(van && van->name == "VAN.BIN" && van->size == 1 && van->attributes == 0x21 && !van->directory());
    CHECK(van && disc.path(*van) == "Media/Cars/VAN.BIN");
    CHECK(van == disc.find("/Media//Cars/VAN.BIN"));
    CHECK(disc.find("") == &disc.root() && disc.find("\\") == &disc.root() && disc.path(disc.root()).empty());
    const DiscEntry* cars = disc.find("Media/Cars");
    CHECK(cars && cars->directory() && names(disc, *cars) == (std::vector<std::string>{"coupe.bin", "VAN.BIN"}));
    CHECK(disc.find("saves") && disc.find("saves")->directory() && disc.list(*disc.find("saves")).empty());
    for (const char* missing : {"b.txt", "Media/Cars/coupe.bi", "Media/Cars/coupe.bin2", "a.txt/a.txt", "saves/a.txt", "Media/..", "."}) CHECK(!disc.find(missing));
    CHECK_EQ(*image.outside, 0u);
}

TEST_CASE(reads) {
    DiscBuilder d = sample();
    const MemoryImage image{d.build()};
    Disc disc;
    CHECK(Disc::open(image.reader(), image.size(), disc));
    std::vector<uint8_t> bytes;
    CHECK(disc.load(*disc.find("default.xbe"), bytes) && bytes == pattern(5000, 1));
    CHECK(disc.load(*disc.find("Media/Cars/coupe.bin"), bytes) && bytes == pattern(2049, 3));
    CHECK(disc.load(*disc.find("empty.dat"), bytes) && bytes.empty());

    const DiscEntry& file = *disc.find("default.xbe");
    const std::vector<uint8_t> all = pattern(5000, 1);
    const auto check = [&](uint64_t offset, size_t count, size_t expected) {
        uint8_t buffer[4200];
        std::memset(buffer, 0xEE, sizeof(buffer));
        size_t got = 12345;
        CHECK(disc.read(file, offset, buffer, count, &got));
        CHECK_EQ(got, expected);
        CHECK(got == expected && (expected == 0 || std::memcmp(buffer, &all[size_t(offset)], expected) == 0));
        CHECK_EQ(buffer[expected], 0xEE);                                       // and nothing behind it
    };
    check(0, 1, 1);
    check(2047, 2, 2);                                                          // over the end of a sector
    check(100, 4100, 4100);
    check(4990, 100, 10);                                                       // over the end of the file: what follows on the disc is not its
    check(4999, 1, 1);
    check(5000, 100, 0);
    check(5000, 0, 0);
    check(~uint64_t(0), 10, 0);
    size_t got = 1;
    uint8_t byte = 0;
    CHECK(disc.read(*disc.find("Media"), 0, &byte, 1, &got) && got == 0);       // a directory's table is not a file
    CHECK_EQ(*image.outside, 0u);
}

// 200 entries take several sectors. No entry crosses into the next one, so each ends in filling.
TEST_CASE(large_directories) {
    DiscBuilder d;
    for (unsigned n = 0; n < 200; ++n) {
        std::string name = "sound_" + std::to_string(n * 7919 % 200);
        name.append(n % 23, 'x');
        d.file("bank/" + name + ".wav", pattern(n + 1, n));
    }
    MemoryImage image{d.build()};
    const auto check = [&] {
        Disc disc;
        std::string error;
        CHECK(Disc::open(image.reader(), image.size(), disc, &error));
        CHECK_STR(error.c_str(), "");
        const DiscEntry* bank = disc.find("BANK");
        CHECK(bank && disc.list(*bank).size() == 200);
        unsigned good = 0;
        for (const auto& n : d.at("bank").children) {
            std::vector<uint8_t> bytes;
            const DiscEntry* e = disc.find("bank/" + n.name);
            good += e && e->name == n.name && disc.load(*e, bytes) && bytes == n.bytes;
        }
        CHECK_EQ(good, 200u);
    };
    CHECK(d.at("bank").size > 3 * 2048);
    check();

    // Offsets that lead to the filling at the end of a sector mean the entry at the beginning of the next.
    unsigned moved = 0;
    const size_t table = size_t(d.at("bank").sector) * 2048;
    for (const auto& n : d.at("bank").children) {
        for (const auto& [child, place] : {std::pair{n.left, n.entry}, std::pair{n.right, n.entry + 2}}) {
            if (child == 0 || child % 2048 != 0 || image.bytes[table + child - 4] != 0xFF || image.bytes[table + child - 1] != 0xFF) continue;
            put16(&image.bytes[place], (child - 4) / 4);
            ++moved;
        }
    }
    CHECK(moved > 0);
    check();
}

TEST_CASE(whole_disc) {
    DiscBuilder d = sample();
    const MemoryImage image{d.build(), kTitlePartition};
    Disc disc;
    std::string error;
    CHECK(Disc::open(image.reader(), image.size(), disc, &error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(disc.partition(), uint64_t(0x18300000));
    std::vector<uint8_t> bytes;
    CHECK(disc.find("media/intro.xmv") && disc.load(*disc.find("media/intro.xmv"), bytes) && bytes == pattern(3 * 2048, 2));
    CHECK_EQ(*image.outside, 0u);

    const MemoryImage other{d.build(), 0x0FD90000};                             // where a disc of the next console has it
    CHECK(!Disc::open(other.reader(), other.size(), disc, &error));
    CHECK(error.find("Xbox 360") != std::string::npos);
    CHECK_EQ(disc.partition(), uint64_t(0x18300000));                           // the disc given is not touched by a failure
}

// What tools leave for a directory without files: a sector of FF (above), a sector of zeros, or no table at all. Several may share it.
TEST_CASE(empty_directories) {
    DiscBuilder d = sample();
    d.folder("none");
    MemoryImage image{d.build()};
    const auto open = [&] { Disc disc; return Disc::open(image.reader(), image.size(), disc) && disc.find("saves") && disc.find("saves")->directory() && disc.list(*disc.find("saves")).empty(); };
    CHECK(open());
    put32(&image.bytes[d.at("none").entry + 4], d.at("saves").sector);          // the same table for both
    CHECK(open());
    std::fill_n(image.bytes.begin() + ptrdiff_t(d.at("saves").sector) * 2048, 2048, uint8_t(0));
    CHECK(open());
    put32(&image.bytes[d.at("saves").entry + 4], 0);
    put32(&image.bytes[d.at("saves").entry + 8], 0);
    CHECK(open());
    CHECK(Disc().list(Disc().root()).empty());
    CHECK(!Disc().find("default.xbe"));
}

TEST_CASE(letters_of_the_console) {
    DiscBuilder d;
    d.file("Caf\xE9-\x99.bin", pattern(10, 1));                                  // Windows-1252: an e with an accent, a trade mark
    d.file("\xD6l.txt", pattern(11, 2));
    const MemoryImage image{d.build()};
    Disc disc;
    CHECK(Disc::open(image.reader(), image.size(), disc));
    const DiscEntry* cafe = disc.find("caf\xC3\xA9-\xE2\x84\xA2.BIN");           // UTF-8
    CHECK(cafe && cafe->size == 10);
    if (cafe) CHECK_STR(cafe->name.c_str(), "Caf\xC3\xA9-\xE2\x84\xA2.bin");
    CHECK(cafe && disc.find("CAF\xC9-\x99.BIN") == cafe);                        // the console's own bytes, and its idea of an upper case letter
    CHECK(disc.find("\xC3\xB6L.TXT") && disc.find("\xC3\xB6L.TXT")->size == 11);
    CHECK(!disc.find("caf\xC3\xA9-\xE2\x82\xAC.bin") && !disc.find("caf\xE6\x97\xA5.bin"));      // another letter, and one the console does not have

    unsigned back = 0;
    for (unsigned c = 1; c < 256; ++c) {
        const std::string one(1, char(c));
        std::string again;
        back += to_console(to_utf8(one), again) && again == one;
    }
    CHECK_EQ(back, 255u);
}

TEST_CASE(threads) {
    DiscBuilder d;
    std::vector<std::vector<uint8_t>> files;
    for (unsigned n = 0; n < 16; ++n) {
        files.push_back(pattern(20'000 + 777 * n, n));
        d.file("stream/" + std::to_string(n), files.back());
    }
    const MemoryImage image{d.build()};
    Disc disc;
    CHECK(Disc::open(image.reader(), image.size(), disc));
    std::atomic<unsigned> wrong{0};
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < 6; ++t) threads.emplace_back([&, t] {
        uint32_t random = t + 1;
        std::vector<uint8_t> buffer(5000);
        for (unsigned n = 0; n < 3000; ++n) {
            random = random * 1664525 + 1013904223;
            const std::vector<uint8_t>& whole = files[random >> 28];
            const DiscEntry* e = disc.find("STREAM/" + std::to_string(random >> 28));
            const size_t offset = (random >> 4) % whole.size(), count = random % buffer.size();
            size_t got = 0;
            if (!e || !disc.read(*e, offset, buffer.data(), count, &got) || got != std::min(count, whole.size() - offset) || std::memcmp(buffer.data(), &whole[offset], got) != 0) ++wrong;
        }
    });
    for (std::thread& t : threads) t.join();
    CHECK_EQ(wrong.load(), 0u);
}

TEST_MAIN_BEGIN
    RUN(directories);
    RUN(reads);
    RUN(large_directories);
    RUN(whole_disc);
    RUN(empty_directories);
    RUN(letters_of_the_console);
    RUN(threads);
TEST_MAIN_END
