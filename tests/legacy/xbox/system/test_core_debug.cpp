// What a title says to a debugger that is not there.
#include "test_core.hpp"
#include "test_seh.hpp"

using namespace core_test;

TEST_CASE(prints) {
    Console c;
    CHECK_EQ(c.call("DbgPrint", {c.string("%s is %d of %08X\r\n"), c.string("this"), 7, 0xBEEF}), 0u);
    CHECK(c.log.back() == "this is 7 of 0000BEEF");
    const size_t lines = c.log.size();
    CHECK_EQ(c.call("DbgPrint", {0}), 0u);
    CHECK_EQ(c.log.size(), lines);
}

TEST_CASE(prompts) {
    Console c;
    const uint32_t answer = c.memory(16);
    std::memset(&c.byte(answer), 0xCC, 16);
    CHECK_EQ(c.call("DbgPrompt", {c.string("Break or ignore? "), answer, 16}), 0u);
    CHECK(c.said("Break or ignore?") && c.byte(answer) == 0 && c.byte(answer + 1) == 0xCC);

    std::string asked;
    Console other({.on_prompt = [&](const std::string& prompt) { asked = prompt; return std::string("ignore"); }});
    const uint32_t text = other.memory(16);
    std::memset(&other.byte(text), 0xCC, 16);
    CHECK_EQ(other.call("DbgPrompt", {other.string("? "), text, 16}), 6u);
    CHECK(asked == "? " && std::memcmp(&other.byte(text), "ignore\0\xCC", 8) == 0);
    std::memset(&other.byte(text), 0xCC, 16);
    CHECK_EQ(other.call("DbgPrompt", {other.string("? "), text, 3}), 3u);       // no room for more, and none for a zero
    CHECK(std::memcmp(&other.byte(text), "ign\xCC", 4) == 0);
    CHECK_EQ(other.call("DbgPrompt", {other.string("? "), 0, 0}), 0u);
}

TEST_CASE(symbols) {
    Console c;
    c.call("DbgLoadImageSymbols", {c.ansi("game.exe"), 0x10000, 0xFFFFFFFF});
    CHECK(c.said("symbols wanted: game.exe at 00010000 (process FFFFFFFF)"));
    c.call("DbgUnLoadImageSymbols", {c.ansi("game.exe"), 0x10000, 0xFFFFFFFF});
    CHECK(c.said("symbols no longer wanted: game.exe at 00010000"));
}

// A breakpoint is an exception: a handler may take it or say "continue", and without one the run ends.
TEST_CASE(breakpoints) {
    using namespace seh_test;
    Bed b;
    b.ctx->ecx.u32 = 11;
    b.ctx->edx.u32 = 12;
    CHECK_EQ(b.ends([&] { b.call("DbgBreakPoint", {}); }), '!');
    CHECK(b.why.find("80000003") != std::string::npos && b.said("80000003"));

    b.frame('a', Take);
    uint32_t eax = 0, eip = 0;
    b.look = [&](ExceptionRecord& r, Context& x) {
        CHECK(r.Code == kBreakpoint && r.Flags == 0 && r.Address == seh_test::kBack && r.Parameters == 3 && r.Information[1] == 11 && r.Information[2] == 12);
        eax = x.Eax;
        eip = x.Eip;
    };
    b.ctx->ecx.u32 = 11;
    b.ctx->edx.u32 = 12;
    CHECK_EQ(b.ends([&] { b.call("DbgBreakPoint", {}); }), 'a');
    CHECK_EQ(eip, seh_test::kBack);

    b.act(b.head(), Continue);
    b.ctx->ecx.u32 = 11;
    b.ctx->edx.u32 = 12;
    CHECK_EQ(b.ends([&] { b.call("DbgBreakPointWithStatus", {0x5757}); }), '.');
    CHECK_EQ(eax, 0x5757u);
}

TEST_MAIN_BEGIN
    RUN(prints);
    RUN(prompts);
    RUN(symbols);
    RUN(breakpoints);
TEST_MAIN_END
