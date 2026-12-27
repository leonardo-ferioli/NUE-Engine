// Discs that lie: every one is refused with a text that names the place, and nothing outside the image is ever asked for.
#include "disc_builder.hpp"
#include "nue_test.h"

#include <functional>

using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

namespace {
struct Sample {
    DiscBuilder builder;
    MemoryImage image;
    Sample() {
        builder.file("default.xbe", pattern(5000, 1));
        builder.file("media/a.bin", pattern(100, 2));
        builder.file("media/b.bin", pattern(200, 3));
        builder.file("media/deep/c.bin", pattern(300, 4));
        builder.file("readme.txt", pattern(50, 5));
        builder.folder("saves");
        image.bytes = builder.build();
    }
    uint8_t* entry(const std::string& path) { return &image.bytes[builder.at(path).entry]; }
    uint8_t* volume() { return &image.bytes[32 * 2048]; }
};

// What the disc says about an image after `damage`.
std::string says(const std::function<void(Sample&)>& damage) {
    Sample s;
    damage(s);
    Disc disc;
    std::string error;
    const bool opened = Disc::open(s.image.reader(), s.image.size(), disc, &error);
    CHECK_EQ(*s.image.outside, 0u);
    CHECK(opened == error.empty());
    return opened ? "fine" : error;
}
bool has(const std::string& text, const std::string& part) {
    const bool found = text.find(part) != std::string::npos;
    if (!found) std::printf("  it says: %s\n", text.c_str());
    return found;
}
}  // namespace

TEST_CASE(volume) {
    CHECK(says([](Sample&) {}) == "fine");
    CHECK(has(says([](Sample& s) { s.volume()[0] ^= 1; }), "no volume of the Xbox"));
    CHECK(has(says([](Sample& s) { s.volume()[0x7FF] ^= 1; }), "descriptor"));
    CHECK(has(says([](Sample& s) { s.image.bytes.resize(33 * 2048 - 1); }), "no volume of the Xbox"));
    CHECK(has(says([](Sample& s) { s.image.bytes.clear(); }), "no volume of the Xbox"));
    CHECK(has(says([](Sample& s) { put32(s.volume() + 0x14, 0xFFFFFFFF); }), "is not in the image"));       // where the root is
    CHECK(has(says([](Sample& s) { put32(s.volume() + 0x18, 0xFFFFFFFF); }), "is not in the image"));       // its size
    CHECK(says([](Sample& s) { put32(s.volume() + 0x18, 0); }) == "fine");                                   // a disc with nothing on it
}

TEST_CASE(trees) {
    CHECK(has(says([](Sample& s) { put16(s.entry("media"), 0xFFFE); }), "points outside itself"));
    CHECK(has(says([](Sample& s) { put16(s.entry("media") + 2, 2048 / 4); }), "points outside itself"));     // just behind the table
    CHECK(says([](Sample& s) { put16(s.entry("media/deep"), 0xFFFF); put16(s.entry("media/deep") + 2, 0xFFFF); }) == "fine");      // some tools write FFFF for none

    // Circles: an entry that leads to itself, two that lead to each other, a directory inside itself.
    const auto place = [](Sample& s, const std::string& folder, const std::string& path) { return uint32_t((s.builder.at(path).entry - size_t(s.builder.at(folder).sector) * 2048) / 4); };
    CHECK(has(says([&](Sample& s) {
        for (const char* path : {"media/a.bin", "media/b.bin", "media/deep"}) if (const uint32_t p = place(s, "media", path)) { put16(s.entry(path), p); return; }
    }), "\"media\" leads to one of its entries twice"));
    CHECK(has(says([&](Sample& s) {
        put16(s.entry("media/a.bin"), place(s, "media", "media/deep"));
        put16(s.entry("media/deep"), place(s, "media", "media/a.bin"));
    }), "twice"));
    CHECK(has(says([](Sample& s) { put32(s.entry("media/deep") + 4, s.builder.at("media").sector); }), "goes in a circle"));
    CHECK(has(says([](Sample& s) { put32(s.entry("saves") + 4, s.builder.root.sector); }), "goes in a circle"));
}

TEST_CASE(entries) {
    CHECK(has(says([](Sample& s) { s.entry("media/deep/c.bin")[13] = 0; }), "\"media/deep\" has an entry without its name"));
    CHECK(has(says([](Sample& s) { put32(s.entry("media/deep") + 8, 16); }), "without its name"));           // the table ends in the name
    CHECK(has(says([](Sample& s) { put32(s.entry("media/deep") + 8, 13); }), "ends inside an entry"));
    CHECK(has(says([](Sample& s) { put32(s.entry("media/deep") + 8, 0x7FFFFFFF); }), "\"media/deep\" is not in the image"));
    CHECK(has(says([](Sample& s) { put32(s.entry("media/a.bin") + 4, 0x7FFFFFFF); }), "\"media/a.bin\" is not in the image"));
    CHECK(has(says([](Sample& s) { put32(s.entry("media/a.bin") + 8, 0xFFFFFFFF); }), "\"media/a.bin\" is not in the image"));
    CHECK(has(says([](Sample& s) { s.image.bytes.resize(s.image.bytes.size() - 2048); }), "the image is not whole"));     // a download that stopped
    CHECK(has(says([](Sample& s) { s.entry("media/b.bin")[14] = 'A'; }), "is there twice"));                  // a.bin and A.bin
    // Names that would lead out of the folder that a disc is extracted to.
    for (const char c : {'/', '\\', ':', '\0', '\n'}) CHECK(has(says([c](Sample& s) { s.entry("media/a.bin")[15] = uint8_t(c); }), "whose name is none"));
    CHECK(has(says([](Sample& s) { uint8_t* e = s.entry("media/a.bin"); e[13] = 2; e[14] = e[15] = '.'; }), "whose name is none"));
    CHECK(has(says([](Sample& s) { uint8_t* e = s.entry("media/a.bin"); e[13] = 1; e[14] = '.'; }), "whose name is none"));
    CHECK(says([](Sample& s) { uint8_t* e = s.entry("media/a.bin"); e[13] = 3; e[14] = e[15] = '.'; }) == "fine");         // "..b" is a name
}

TEST_CASE(image_that_cannot_be_read) {
    Sample s;
    const ReadImage whole = s.image.reader();
    const uint64_t media = uint64_t(s.builder.at("media").sector) * 2048, file = uint64_t(s.builder.at("media/a.bin").sector) * 2048;
    Disc disc;
    std::string error;
    CHECK(!Disc::open([&](uint64_t offset, void* buffer, size_t bytes) { return offset != media && whole(offset, buffer, bytes); }, s.image.size(), disc, &error));
    CHECK(has(error, "\"media\" cannot be read"));
    CHECK(Disc::open([&](uint64_t offset, void* buffer, size_t bytes) { return offset != file && whole(offset, buffer, bytes); }, s.image.size(), disc));
    uint8_t buffer[200];
    size_t got = 7;
    CHECK(!disc.read(*disc.find("media/a.bin"), 0, buffer, sizeof(buffer), &got) && got == 0);
    CHECK(disc.read(*disc.find("media/a.bin"), 1, buffer, sizeof(buffer), &got) && got == 99);
    std::vector<uint8_t> bytes;
    CHECK(!disc.load(*disc.find("media/a.bin"), bytes));
}

// Directories that each hold the next one twice would have 2^n entries: a table may be reached once only, so it stops at the second.
TEST_CASE(a_tree_that_multiplies) {
    DiscBuilder d;
    std::string path;
    for (unsigned n = 0; n < 24; ++n) {
        d.folder(path + "a");
        d.folder(path + "b");
        path += "a/";
    }
    d.file(path + "end", pattern(1, 1));
    MemoryImage image{d.build()};
    path.clear();
    for (unsigned n = 0; n < 24; ++n) {
        put32(&image.bytes[d.at(path + "b").entry + 4], d.at(path + "a").sector);
        path += "a/";
    }
    Disc disc;
    std::string error;
    CHECK(!Disc::open(image.reader(), image.size(), disc, &error));
    CHECK(has(error, "goes in a circle"));
}

// Any byte of the volume's descriptor and of the tables, several values: an answer, never a crash nor a read outside the image; and what opens can be used.
TEST_CASE(any_byte) {
    Sample s;
    std::vector<size_t> places;
    for (size_t n = 0; n < 0x24; ++n) places.push_back(32 * 2048 + n);
    for (const DiscBuilder::Node* directory : {&s.builder.root, &s.builder.at("media"), &s.builder.at("media/deep")})
        for (size_t n = 0; n < 160; ++n) places.push_back(size_t(directory->sector) * 2048 + n);
    unsigned opened = 0, refused = 0;
    for (const size_t place : places) {
        const uint8_t before = s.image.bytes[place];
        for (const uint8_t value : {0x00, 0x01, 0x04, 0x10, 0x7F, 0x80, 0xFE, 0xFF}) {
            s.image.bytes[place] = value;
            Disc disc;
            std::string error;
            if (!Disc::open(s.image.reader(), s.image.size(), disc, &error)) { refused += !error.empty(); continue; }
            ++opened;
            for (const DiscEntry& e : disc.all()) {
                std::vector<uint8_t> bytes;
                const bool found = disc.find(disc.path(e)) == &e, read = disc.load(e, bytes);
                if (!found || !read) { CHECK(found); CHECK(read); }
            }
        }
        s.image.bytes[place] = before;
    }
    CHECK_EQ(opened + refused, unsigned(places.size() * 8));
    CHECK(opened > 100 && refused > 100);
    CHECK_EQ(*s.image.outside, 0u);
}

TEST_MAIN_BEGIN
    RUN(volume);
    RUN(trees);
    RUN(entries);
    RUN(image_that_cannot_be_read);
    RUN(a_tree_that_multiplies);
    RUN(any_byte);
TEST_MAIN_END
