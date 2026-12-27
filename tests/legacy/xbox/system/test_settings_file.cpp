// What a title saves is there in the next run, unless the host program has changed its mind since.
#include "test_core.hpp"
#include "legacy/xbox/loader/engine.hpp"

using namespace core_test;

static uint32_t number(Console& c, uint32_t index) {
    const uint32_t at = c.memory(8);
    CHECK_EQ(c.call("ExQueryNonVolatileSetting", {index, 0, at, 4, 0}), 0u);
    return c.word(at);
}
static void save(Console& c, uint32_t index, uint32_t value) {
    const uint32_t at = c.memory(4);
    c.word(at) = value;
    CHECK_EQ(c.call("ExSaveNonVolatileSetting", {index, 4, at, 4}), 0u);
}
static std::string file() { const std::vector<uint8_t> b = xbox_test::load("user:xbox/settings.txt"); return std::string(b.begin(), b.end()); }

TEST_CASE(runs) {
    xbox_test::Engine engine;
    SystemConfig config;
    config.hard_disk = "user:xbox/";
    {
        Console c(config);
        CHECK_EQ(number(c, 7), 1u);
        CHECK(file().empty());                              // a title that only reads leaves nothing
        save(c, 7, 3);
        save(c, 9, 2);
        save(c, 9, 0);                                      // as the host program has it: no line
        save(c, 0x12, 5);
        CHECK(!c.said("cannot be written"));
    }
    CHECK(file() == "NUE: saved settings of an Xbox title\n0007 01000000 03000000\n0012 01000000 05000000\n");
    {
        Console c(config);
        CHECK(number(c, 7) == 3 && number(c, 9) == 0 && number(c, 0x12) == 5);
    }
    config.language = 4;                                    // the owner chooses another language in the host program
    {
        Console c(config);
        CHECK(number(c, 7) == 4 && number(c, 0x12) == 5);
        save(c, 0x11, 1);
    }
    CHECK(file() == "NUE: saved settings of an Xbox title\n0011 00000000 01000000\n0012 01000000 05000000\n");       // and the old line is gone
}

TEST_CASE(refurbished) {
    xbox_test::Engine engine;
    SystemConfig config;
    config.hard_disk = "user:xbox/";
    int64_t first = 0;
    for (uint32_t run = 1; run <= 3; ++run) {
        Console c(config);
        const uint32_t info = c.memory(16);
        CHECK_EQ(c.call("ExReadWriteRefurbInfo", {info, 16, 0}), 0u);
        CHECK_EQ(c.word(info + 4), run);
        int64_t since;
        std::memcpy(&since, &c.byte(info + 8), 8);
        if (run == 1) first = since;
        CHECK_EQ(since, first);
    }
    config.launch_data.assign(4096, 0);                     // started by another executable, not switched on
    Console c(config);
    const uint32_t info = c.memory(16);
    c.call("ExReadWriteRefurbInfo", {info, 16, 0});
    CHECK_EQ(c.word(info + 4), 3u);
}

// Files that are something else, or damaged.
TEST_CASE(other_files) {
    xbox_test::Engine engine;
    SystemConfig config;
    config.hard_disk = "user:xbox/";
    const auto write = [](const std::string& text) { CHECK_EQ(nue_file_save("user:xbox/settings.txt", text.data(), text.size()), NUE_OK); };
    write("a letter\n0007 01000000 03000000\n");
    { Console c(config); CHECK(number(c, 7) == 1 && c.said("is not a file of saved settings")); }
    CHECK(file().starts_with("a letter"));
    write("NUE: saved settings of an Xbox title\r\n0007 01000000 03000000\r\n\r\n0008\nzzzz 1 2\n0099 01000000 03000000\n0009 00000000 0200000\n0100 00 11\n00ff 00 00\n0011 00000000 02000000");
    Console c(config);
    CHECK(number(c, 7) == 3 && number(c, 8) == 0x001F0000 && number(c, 9) == 0 && number(c, 0x11) == 2);
    for (const char* line : {"no setting: 0008", "no setting: zzzz", "no setting: 0099", "no setting: 0009", "no setting: 0100", "no setting: 00ff"}) CHECK(c.said(line));
}

TEST_MAIN_BEGIN
    RUN(runs);
    RUN(refurbished);
    RUN(other_files);
TEST_MAIN_END
