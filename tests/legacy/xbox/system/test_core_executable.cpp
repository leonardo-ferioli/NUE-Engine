// Sections that come and go, on an executable that the test makes.
#include "test_core.hpp"
#include "legacy/xbox/xbe_builder.hpp"

using namespace core_test;

TEST_CASE(sections) {
    xbox_test::XbeBuilder x;
    std::vector<uint8_t> imports(16);
    const uint32_t slots[4] = {0x80000000 | 327, 0x80000000 | 8, 0x80000000 | 156, 0};
    std::memcpy(imports.data(), slots, 16);
    x.section(".text", 0x11000, {0xC3}, xbox_test::kCode);
    x.section(".rdata", 0x12000, imports, xbox_test::kPreload);
    x.section("LEVEL", 0x13000, {1, 2, 3, 4}, xbox_test::kWritable, 0x20);
    x.entry = 0x11000;
    x.imports = 0x12000;
    const std::vector<uint8_t> file = x.build();

    Console c;
    CHECK_EQ(c.call("XeLoadSection", {x.header_of(2)}), uint32_t(kStatusInvalidParameter));      // no executable yet
    loader::Target target;                                  // as Bridge::load does it
    target.base = c.bridge.memory().base();
    target.map = [&](uint32_t address, uint32_t bytes) { return c.bridge.memory().map(address, bytes); };
    target.resolve = [&](uint32_t ordinal) { return c.bridge.exports().address(ordinal); };
    std::string error;
    CHECK(loader::Image::load(file, target, c.bridge.image(), &error));
    CHECK(c.word(0x12000) == c.variable("XeLoadSection") && c.word(0x12004) == c.variable("DbgPrint") && c.word(0x12008) == c.variable("KeTickCount"));

    const uint32_t section = x.header_of(2), references = section + 0x18;
    CHECK(c.word(references) == 0 && c.word(0x13000) == 0);
    CHECK_EQ(c.call("XeUnloadSection", {section}), uint32_t(kStatusInvalidParameter));
    CHECK_EQ(c.call("XeLoadSection", {section}), 0u);
    CHECK(c.word(references) == 1 && c.word(0x13000) == 0x04030201);
    c.word(0x13000) = 0;                                    // the title changes its data: a second load leaves it alone
    CHECK_EQ(c.call("XeLoadSection", {section}), 0u);
    CHECK(c.word(references) == 2 && c.word(0x13000) == 0);
    CHECK_EQ(c.call("XeUnloadSection", {section}), 0u);
    CHECK_EQ(c.call("XeUnloadSection", {section}), 0u);
    CHECK_EQ(c.call("XeUnloadSection", {section}), uint32_t(kStatusInvalidParameter));
    CHECK_EQ(c.word(references), 0u);
    CHECK_EQ(c.call("XeLoadSection", {section}), 0u);       // fresh from the file
    CHECK_EQ(c.word(0x13000), 0x04030201u);
    CHECK_EQ(c.call("XeLoadSection", {section + 4}), uint32_t(kStatusInvalidParameter));
}

TEST_MAIN_BEGIN
    RUN(sections);
TEST_MAIN_END
