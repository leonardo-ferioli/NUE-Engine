// The description of a program survives its folder, and a stop goes to the handler.
#include "nue_legacy/arm/fiber.hpp"
#include "nue_legacy/arm/program.hpp"
#include "nue_legacy/arm/stop.hpp"
#include "nue_test.h"

#include <stdexcept>

using namespace nue::legacy::arm;

TEST_CASE(round_trip) {
    Program p;
    p.name = "ov029";
    p.isa = Isa::V5TE;
    p.processor = 1;
    p.overlay = 29;
    p.entry = 0x02000801;
    p.id = {0, 0xAB, 0xFF};
    Segment s;
    s.name = "code in fast memory";
    s.address = 0x01FF8000;
    s.size = 0x20;
    s.execute = true;
    s.bytes = {1, 2, 3, 4};
    s.stored_at = 0x02001000;
    p.segments.push_back(s);
    s.name.clear();
    s.address = 0x02100000;
    s.execute = false;
    s.write = true;
    s.stored_at = kNowhere;
    p.segments.push_back(s);
    p.functions = {{0x01FF8000, 0, "a name with spaces", false}, {0x01FF8001, 4, "", true}};
    p.imports = {{0x10, "sdk", "_ZN2nn2os4WaitEv", false, true}, {0x18, "", "stdout", true, false}};
    p.pointers = {{0x02100000, 0x01FF8001}};
    p.data = {{0x01FF8002, 2, "padding"}};
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "nue_test_arm_program";
    std::string error;
    CHECK(save(p, folder, &error));
    Program q;
    CHECK(load(folder, q, &error));
    CHECK_STR(q.name.c_str(), "ov029");
    CHECK(q.isa == p.isa && q.processor == 1 && q.overlay == 29 && q.entry == p.entry && q.eh_frame_header == kNowhere && q.id == p.id);
    CHECK_EQ(q.segments.size(), 2u);
    CHECK_STR(q.segments[0].name.c_str(), "code in fast memory");
    CHECK(q.segments[0].bytes == p.segments[0].bytes && q.segments[0].stored_at == 0x02001000 && q.segments[1].write && q.segments[1].stored_at == kNowhere);
    CHECK(q.functions.size() == 2 && q.functions[0].name == "a name with spaces" && q.functions[1].guess && q.functions[1].size == 4);
    CHECK(q.imports.size() == 2 && q.imports[0].weak && q.imports[0].name == "_ZN2nn2os4WaitEv" && q.imports[1].data && q.imports[1].library.empty());
    CHECK(q.pointers.size() == 1 && q.pointers[0].target == 0x01FF8001 && q.data.size() == 1 && q.data[0].note == "padding");
    CHECK_EQ(code_hash(q), code_hash(p));
    CHECK_EQ(q.bytes(0x01FF8001, 3).size(), 3u);
    CHECK(q.bytes(0x01FF8002, 4).empty() && q.find(0x02000000) == nullptr);
    std::filesystem::remove_all(folder);
    CHECK(!load(folder, q, &error) && !error.empty());
}

TEST_CASE(stops) {
    set_stop_handler([](const char* text) { throw std::runtime_error(text); });
    std::string said;
    try { stop("arm: %d and %s", 7, "a word"); } catch (const std::runtime_error& e) { said = e.what(); }
    set_stop_handler(nullptr);
    CHECK_STR(said.c_str(), "arm: 7 and a word");
    CHECK(first_time("nue_test") && !first_time("nue_test") && first_time("nue_test", 1));
}

static Fiber *g_main, *g_other;
static int g_steps, g_by = 3;
TEST_CASE(fibers) {
    g_main = fiber_from_thread();
    g_other = fiber_create(256 * 1024, [](void* by) { for (;;) { g_steps += *static_cast<int*>(by); fiber_switch(g_other, g_main); } }, &g_by);
    CHECK(g_main && g_other);
    for (int i = 0; i < 4; ++i) fiber_switch(g_main, g_other);
    CHECK_EQ(g_steps, 12);
    fiber_destroy(g_other);
    fiber_end_thread(g_main);
}

TEST_MAIN_BEGIN
RUN(round_trip);
RUN(stops);
RUN(fibers);
TEST_MAIN_END
