// What an executable says beside its code: thread-local storage, features of its libraries, the names of the program it was made from, its pictures.
#include "legacy/xbox/xbe_builder.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

namespace {
constexpr uint32_t kText = 0x11000, kBlock = 0x12000, kDirectory = kBlock + 0x20, kTemplate = kBlock + 0x40, kIndex = kBlock + 0x60, kCallbacks = kBlock + 0x70;

struct Words {                                                                  // a section of data, by address
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x100);
    void put(uint32_t address, std::initializer_list<uint32_t> words) { for (const uint32_t w : words) { std::memcpy(&bytes[address - kBlock], &w, 4); address += 4; } }
};
XbeBuilder sample() {
    Words d;
    d.put(kBlock, {0x80000031, 0});
    d.put(kDirectory, {kTemplate, kTemplate + 10, kIndex, kCallbacks, 24, 0x00300000});
    d.put(kCallbacks, {kText + 1, kText + 2, 0, kText});
    XbeBuilder x;
    x.section(".text", kText, {0xC3, 0xC3, 0xC3, 0xC3}, kCode, 0x40);
    x.section(".data", kBlock, d.bytes, kData, 0x800);
    x.entry = kText;
    x.imports = kBlock;
    x.tls = kDirectory;
    return x;
}
// The sample with other words in its directory.
std::vector<uint8_t> with(uint32_t offset, uint32_t value) {
    XbeBuilder x = sample();
    std::memcpy(&x.sections[1].bytes[kDirectory - kBlock + offset], &value, 4);
    return x.build();
}
struct Memory {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x40000);
    Target target() { return {bytes.data(), [](uint32_t, uint32_t) { return true; }, [](uint32_t ordinal) { return ordinal; }}; }
};
}  // namespace

TEST_CASE(thread_local_storage) {
    const std::vector<uint8_t> file = sample().build();
    Xbe x;
    std::string error;
    CHECK(parse(file, x, &error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(x.tls_directory, kDirectory);
    CHECK(x.tls.data_begin == kTemplate && x.tls.data_end == kTemplate + 10 && x.tls.index == kIndex && x.tls.zero_fill == 24 && x.tls.characteristics == 0x00300000);
    CHECK(x.tls.callbacks == std::vector<uint32_t>({kText + 1, kText + 2}));
    CHECK(to_program(file, x, "game").functions == x.tls.callbacks);            // the recompiler finds them by nothing else

    CHECK(parse(with(12, kBlock), x) && x.tls.callbacks.empty());                // a list whose first word is no address of code
    CHECK(parse(with(12, 0xFFFFFFFC), x) && x.tls.callbacks.empty());           // and one that is nowhere
    CHECK(parse(with(12, 0), x) && x.tls.callbacks.empty());
    CHECK(parse(with(8, 0), x) && x.tls.index == 0);

    XbeBuilder none = sample();
    none.tls = 0;
    CHECK(parse(none.build(), x) && x.tls.data_end == 0 && to_program(none.build(), x, "game").functions.empty());
}

TEST_CASE(a_directory_that_lies) {
    Xbe x;
    std::string error;
    const auto refused = [&](const std::vector<uint8_t>& file, const char* what) {
        Memory memory;
        Image image;
        error.clear();
        const bool both = !parse(file, x) && !Image::load(file, memory.target(), image, &error);
        return both && error.find(what) != std::string::npos;
    };
    for (const uint32_t place : {0x5u, 0x9FFFu, 0x11002u, kBlock + 0x100, kBlock + 0xF0, 0xFFFFFFF0u}) {      // nowhere, in no section, over the end of a section's bytes
        XbeBuilder b = sample();
        b.tls = place;
        CHECK(refused(b.build(), "TLS directory is not in the file"));
    }
    CHECK(refused(with(0, 0x5000), "TLS data"));                                // begins below the image
    CHECK(refused(with(4, 0x7FFFFFFF), "TLS data"));                            // ends behind it
    CHECK(refused(with(4, kTemplate - 1), "TLS data"));                         // ends before it begins
    CHECK(refused(with(8, 0x5000), "TLS index"));
    CHECK(refused(with(8, 0x12FFE), "TLS index"));                              // half of it
    CHECK(parse(with(4, kTemplate), x));                                        // no bytes at all is fine
}

// The start code of a title uses the directory before the title can load a section.
TEST_CASE(a_directory_that_is_not_there_at_the_start) {
    XbeBuilder b = sample();
    Words late;
    std::memcpy(&late.bytes[0], &b.sections[1].bytes[kDirectory - kBlock], 24);
    b.section("LATE", 0x13000, late.bytes, kWritable);
    const auto loads = [](const XbeBuilder& x) {
        Memory memory;
        Image image;
        std::string error;
        const std::vector<uint8_t> file = x.build();
        const bool ok = Image::load(file, memory.target(), image, &error);
        CHECK(ok == error.empty());
        return ok;
    };
    CHECK(loads(b));                                                            // the directory in .data
    b.tls = 0x13000;
    CHECK(!loads(b));
    b.sections[2].flags |= kPreload;
    CHECK(loads(b));
    b.sections[2].flags = kWritable;
    b.tls = kDirectory;
    const uint32_t index = 0x13080;
    std::memcpy(&b.sections[1].bytes[kDirectory - kBlock + 8], &index, 4);
    CHECK(!loads(b));
}

TEST_CASE(libraries_and_features) {
    XbeBuilder b = sample();
    b.libraries = {{"XAPILIB", 1, 0, 5849, 0x2001}, {"D3D8LTCG", 1, 0, 5849, 1}, {"XBOXKRNL", 1, 0, 5838, 0xA000}};
    b.features = {{"XBOXLIVE", 1, 0, 5849, 3}};
    Xbe x;
    CHECK(parse(b.build(), x));
    CHECK(x.libraries.size() == 3 && x.libraries[1].name == "D3D8LTCG" && x.libraries[2].build == 5838 && x.libraries[0].flags == 0x2001);
    CHECK(x.features.empty());                                                  // the smallest header ends before their words: what is there is the certificate
    for (const uint32_t size : {0x180u, 0x184u}) {
        b.header_size = size;
        CHECK(parse(b.build(), x));
        CHECK_STR(x.certificate.title_name.c_str(), "NUE");
        CHECK(x.sections.size() == 2 && x.sections[0].header == b.header_of(0) && x.libraries.size() == 3);
        CHECK(x.features.size() == 1 && x.features[0].name == "XBOXLIVE" && x.features[0].major == 1 && x.features[0].build == 5849 && x.features[0].flags == 3);
    }
    std::vector<uint8_t> file = b.build();                                      // nothing runs by them: damage leaves them out
    const auto put = [&](size_t at, uint32_t v) { std::memcpy(&file[at], &v, 4); };
    put(0x178, 0x7FFFFFF0);
    CHECK(parse(file, x) && x.features.empty() && x.libraries.size() == 3);
    put(0x178, 0x10FF8);
    CHECK(parse(file, x) && x.features.empty());
    put(0x178, 0x10000);
    put(0x17C, 0xFFFFFFFF);
    CHECK(parse(file, x) && x.features.empty());
}

TEST_CASE(names_of_the_program) {
    XbeBuilder b = sample();
    Xbe x;
    CHECK(parse(b.build(), x) && x.debug_path.empty() && x.debug_file.empty() && x.debug_file_unicode.empty());
    b.debug_path = "d:\\work\\release\\title.exe";
    b.debug_file_unicode = u"titl\u00E9.exe";
    std::vector<uint8_t> file = b.build();
    CHECK(parse(file, x));
    CHECK_STR(x.debug_path.c_str(), "d:\\work\\release\\title.exe");
    CHECK_STR(x.debug_file.c_str(), "title.exe");
    CHECK_STR(x.debug_file_unicode.c_str(), "titl\xC3\xA9.exe");
    for (const size_t field : {0x14C, 0x150, 0x154}) for (const uint32_t v : {1u, 0x10FFFu, 0x7FFFFFFFu, 0xFFFFFFFFu}) {
        std::vector<uint8_t> damaged = file;
        std::memcpy(&damaged[field], &v, 4);
        CHECK(parse(damaged, x) && x.imports.size() == 1);
    }
}

TEST_CASE(pictures) {
    XbeBuilder b = sample();
    const std::vector<uint8_t> title = {'X', 'P', 'R', '0', 1, 2, 3}, save = {'X', 'P', 'R', '0', 9};
    b.section("$$XTIMAGE", 0x13000, title, 8);                                  // an inserted file, not loaded by the kernel
    b.section("$$XSIMAGE", 0x13020, save, 8);
    const std::vector<uint8_t> file = b.build();
    Xbe x;
    CHECK(parse(file, x));
    const auto is = [](std::span<const uint8_t> a, const std::vector<uint8_t>& v) { return std::equal(a.begin(), a.end(), v.begin(), v.end()); };
    CHECK(is(inserted_file(file, x), title));
    CHECK(is(inserted_file(file, x, kSaveImage), save));
    CHECK(inserted_file(file, x, "$$SOUND").empty());
    const std::vector<uint8_t> plain = sample().build();
    CHECK(parse(plain, x) && inserted_file(plain, x).empty());
}

TEST_MAIN_BEGIN
    RUN(thread_local_storage);
    RUN(a_directory_that_lies);
    RUN(a_directory_that_is_not_there_at_the_start);
    RUN(libraries_and_features);
    RUN(names_of_the_program);
    RUN(pictures);
TEST_MAIN_END
