// Executables made here, read, unpacked and put in memory; and files that lie.
#include "legacy/xbox/xbe_builder.hpp"
#include "nue_legacy/xbox/loader/kernel_exports.hpp"
#include "nue_legacy/xbox/loader/xbe.hpp"
#include "nue_test.h"

#include <memory>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::loader;
using namespace xbox_test;

static XbeBuilder sample() {
    XbeBuilder x;
    x.section(".text", 0x11000, {0xC3, 0x90, 0x90}, kCode, 0x100);
    std::vector<uint8_t> data(16);
    const uint32_t table[4] = {0x80000008, 0x8000009C, 0x80000031, 0};
    std::memcpy(data.data(), table, 16);
    x.section(".rdata", 0x12000, data, kPreload);
    x.section("LATE", 0x12100, {1, 2, 3, 4}, kExecutable, 0x20);
    x.entry = 0x11000;
    x.imports = 0x12000;
    return x;
}

TEST_CASE(reads) {
    const std::vector<uint8_t> file = sample().build();
    Xbe x;
    std::string error;
    CHECK(parse(file, x, &error));
    CHECK_STR(error.c_str(), "");
    CHECK(x.keys == XbeKeys::Retail && x.entry == 0x11000 && x.imports_address == 0x12000);
    CHECK(x.imports == std::vector<uint32_t>({8, 156, 49}));
    CHECK(x.sections.size() == 3 && x.sections[2].name == "LATE" && x.sections[0].size == 0x100 && x.sections[0].file_size == 3);
    CHECK_STR(x.certificate.title_name.c_str(), "NUE");
    CHECK_EQ(x.certificate.title_id, 0x4E550001u);
    const nue::legacy::x86::Program p = to_program(file, x, "game");
    CHECK(p.executable(0x11000) && p.executable(0x12100) && !p.executable(0x12000));
    CHECK(p.imports.size() == 3 && p.imports[1].data && !p.imports[0].data && !p.imports[2].returns && p.imports[2].slot == 0x12008);
    CHECK_STR(p.imports[0].name.c_str(), "xboxkrnl:8 DbgPrint");
}

TEST_CASE(other_keys) {
    const struct { uint32_t entry, imports; XbeKeys keys; } all[] = {{0x94859D4B, 0xEFB1F152, XbeKeys::Debug}, {0xE682F45B, 0x46437DCD, XbeKeys::Beta}, {0x40B5C16E, 0x2290059D, XbeKeys::Chihiro}};
    for (const auto& k : all) {
        XbeBuilder b = sample();
        b.entry_key = k.entry;
        b.imports_key = k.imports;
        Xbe x;
        CHECK(parse(b.build(), x));
        CHECK(x.keys == k.keys && x.entry == 0x11000 && x.imports.size() == 3);
    }
}

TEST_CASE(in_memory) {
    const std::vector<uint8_t> file = sample().build();
    std::vector<uint8_t> memory(0x20000, 0xEE);
    uint32_t mapped = 0;
    Target t;
    t.base = memory.data();
    t.map = [&](uint32_t address, uint32_t bytes) { std::memset(&memory[address], 0, bytes); mapped += bytes; return true; };
    t.resolve = [](uint32_t ordinal) { return 0xB0000000 + ordinal; };
    Image image;
    std::string error;
    CHECK(Image::load(file, t, image, &error));
    const auto get = [&](uint32_t a) { uint32_t v; std::memcpy(&v, &memory[a], 4); return v; };
    const auto count = [&](uint32_t a) { uint16_t v; std::memcpy(&v, &memory[a], 2); return v; };
    CHECK_EQ(mapped, 0x3000u);
    CHECK(get(0x10000) == 0x48454258 && memory[0x11000] == 0xC3 && memory[0x11003] == 0);
    CHECK(get(0x12000) == 0xB0000008 && get(0x12004) == 0xB000009C && get(0x1200C) == 0);
    const XbeSection& late = image.xbe().sections[2];
    CHECK_EQ(get(0x12100), 0u);                                                // not preloaded
    CHECK_EQ(image.load_section(late.header), kStatusSuccess);
    CHECK_EQ(image.load_section(late.header), kStatusSuccess);
    CHECK_EQ(get(0x12100), 0x04030201u);
    CHECK_EQ(get(late.header + 0x18), 2u);
    CHECK_EQ(count(late.head_count), 2u);                                      // it and its neighbour
    CHECK_EQ(image.unload_section(late.header), kStatusSuccess);
    CHECK_EQ(image.unload_section(late.header), kStatusSuccess);
    CHECK(image.unload_section(late.header) != kStatusSuccess);
    CHECK_EQ(count(late.head_count), 1u);
    CHECK(image.load_section(0x10000) != kStatusSuccess);
    Xbe x;
    parse(file, x);
    CHECK(image.code_hash() == nue::legacy::x86::code_hash(to_program(file, x, "game")));
}

TEST_CASE(damaged) {
    const std::vector<uint8_t> good = sample().build();
    Xbe x;
    std::string error;
    CHECK(!parse({}, x, &error) && !error.empty());
    for (const size_t length : {size_t(4), size_t(0x100), size_t(0x177), size_t(0x400), size_t(0x1001)}) CHECK(!parse({good.data(), length}, x, &error));
    const auto with = [&](size_t at, uint32_t v) { std::vector<uint8_t> f = good; std::memcpy(&f[at], &v, 4); return f; };
    CHECK(!parse(with(0, 0), x));                                              // magic
    CHECK(!parse(with(0x104, 0x400000), x));                                   // base
    CHECK(!parse(with(0x108, 0xFFFFFFFF), x));                                 // size of the headers
    CHECK(!parse(with(0x11C, 0x00FFFFFF), x));                                 // number of sections
    CHECK(!parse(with(0x120, 0x0FFFFFF0), x));                                 // where they are
    CHECK(!parse(with(0x118, 0x10FF0), x));                                    // certificate over the end
    CHECK(!parse(with(0x348 + 12, 0x7FFFFFFF), x));                            // a section outside the file
    CHECK(!parse(with(0x348 + 4, 0x7FFFFFFF), x));                             // and outside the image
    CHECK(!parse(with(0x158, 0x11FFC ^ 0x5B6D40B6), x));                       // an import table that is not one
    unsigned survived = 0;                                                     // any word of the header, any value: an answer, never a crash
    for (size_t at = 0; at < 0x400; at += 4) for (const uint32_t v : {0u, 1u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu, 0x10FFFu}) { parse(with(at, v), x); ++survived; }
    CHECK_EQ(survived, 1536u);
}

TEST_CASE(exports) {
    static_assert(ordinal_of("NtCreateFile") == 190 && ordinal_of("InterlockedIncrement") == 53 && ordinal_of("Nothing") == 0);
    static_assert(find_export(66)->argument_bytes == 40 && find_export(53)->kind == ExportKind::Fastcall && find_export(8)->kind == ExportKind::Cdecl && find_export(156)->kind == ExportKind::Data);
    CHECK_EQ(std::size(kKernelExports), size_t(371));
    CHECK(!returns(49) && returns(8));
}

TEST_MAIN_BEGIN
    RUN(reads);
    RUN(other_keys);
    RUN(in_memory);
    RUN(damaged);
    RUN(exports);
TEST_MAIN_END
