// Clock, device map, strands and the program description.
#include "nue_legacy/mips/clock.hpp"
#include "nue_legacy/mips/device.hpp"
#include "nue_legacy/mips/program.hpp"
#include "nue_legacy/mips/strand.hpp"
#include "mips/asm/assembler.hpp"
#include "mips/support/test_bus.hpp"
#include "nue_test.h"

using namespace nue::legacy::mips;

TEST_CASE(events_in_order) {
    test::TestBus bus;
    std::vector<int> order;
    Event a([&](uint64_t) { order.push_back(1); }), b([&](uint64_t when) { order.push_back(2); CHECK(when == 50); CHECK(bus.clock().now() >= 50); }), c([&](uint64_t) { order.push_back(3); });
    bus.clock().at(a, 100);
    bus.clock().at(b, 50);
    bus.clock().at(c, 100);
    bus.advance(60);
    CHECK_EQ(order.size(), size_t(1));
    CHECK(bus.clock().now() == 60);
    bus.clock().at(a, 200);                                        // moved behind c
    bus.advance(200);
    CHECK_EQ(order.size(), size_t(3));
    CHECK(order == (std::vector<int>{2, 3, 1}));
    CHECK(!bus.clock().skip());                                    // nothing is left to happen
}

class Echo final : public Device {
public:
    uint32_t last = 0;
    unsigned width = 0;
    uint64_t read(uint32_t address, unsigned bytes) override { width = bytes; return address & 0xFF; }
    void write(uint32_t address, uint64_t value, unsigned bytes) override { last = address; width = bytes; CHECK(value == 0xAB); }
};

TEST_CASE(devices) {
    DeviceMap map;
    Echo first, second;
    map.add(0x1000, 0x100, first, "first");
    map.add(0x1080, 0x10, second, "second");
    unsigned unclaimed = 0;
    map.unclaimed = [&](uint32_t, uint64_t, unsigned, bool) { ++unclaimed; };
    CHECK(map.find(0x1084) == &second);
    CHECK(map.find(0x1090) == &first);
    CHECK_STR(map.name_of(0x1084), "second");
    CHECK(map.read(0x1008, 2) == 8);
    map.write(0x1088, 0xAB, 4);
    CHECK_EQ(second.last, 0x1088u);
    CHECK(map.read(0x5000, 4) == 0);
    CHECK_EQ(unclaimed, 1u);
    map.remove(second);
    CHECK(map.find(0x1084) == &first);
}

struct Turns { Strand* main = nullptr; Strand* other = nullptr; std::vector<int> order; };
static void other(void* p) {
    Turns* t = static_cast<Turns*>(p);
    double x = 0.5;                                                // registers that must survive a switch
    t->order.push_back(2);
    Strand::switch_to(t->main);
    x *= 4;
    t->order.push_back(int(x) + 2);
    Strand::leave(t->main);
}

TEST_CASE(strands) {
    Turns t;
    t.main = Strand::adopt();
    CHECK(t.main != nullptr);
    CHECK(Strand::adopt() == nullptr);
    CHECK(Strand::current() == t.main);
    t.other = Strand::create(other, &t, 256 * 1024);
    CHECK(t.other != nullptr);
    t.order.push_back(1);
    Strand::switch_to(t.other);
    t.order.push_back(3);
    Strand::switch_to(t.other);                                    // it ends and is freed
    CHECK(t.order == (std::vector<int>{1, 2, 3, 4}));
    Strand* never = Strand::create(other, &t);
    Strand::destroy(never);
    Strand::destroy(t.main);
    CHECK(Strand::current() == nullptr);
}

TEST_CASE(program_file) {
    using namespace test;
    Assembler a(0x80010000);
    a.function("main");
    auto end = a.label();
    a.beq(a0, zero, end);
    a.nop();
    a.jal(end);
    a.nop();
    a.bind(end);
    a.jr(ra);
    a.nop();
    Program p = a.program(Profile::r3000a, "small", 0, 0x100);
    p.imports.push_back({"libc", "puts", 7, 0x80010080});
    const std::vector<uint8_t> file = p.save();
    Program q;
    std::string error;
    CHECK(Program::load(file.data(), file.size(), &q, &error));
    CHECK_EQ(q.sections.size(), size_t(1));
    CHECK_EQ(q.sections[0].size, 0x100u);
    CHECK_EQ(q.symbols.size(), size_t(1));
    CHECK_EQ(q.symbols[0].size, 24u);
    CHECK_EQ(q.relocations.size(), size_t(1));
    CHECK_STR(q.imports[0].name.c_str(), "puts");
    uint32_t word = 0;
    CHECK(q.read_word(0x80010000, &word));
    CHECK_EQ(word, 0x10800003u);                                   // beq a0, zero, +3
    CHECK(q.read_word(0x80010008, &word));
    CHECK_EQ(word, 0x0C004004u);                                   // jal 80010010
    CHECK(q.read_word(0x800100FC, &word) && word == 0);            // beyond the bytes: zeros
    CHECK(!q.read_word(0x80010100, &word));
    for (size_t n = 0; n < file.size(); n += 3) CHECK(!Program::load(file.data(), n, &q, &error));
}

TEST_CASE(big_endian_program) {
    using namespace test;
    Assembler a(0x80000400, true);
    a.jr(ra);
    a.nop();
    const Program p = a.program(Profile::vr4300, "be");
    CHECK_EQ(int(p.sections[0].bytes[0]), 0x03);
    uint32_t word = 0;
    CHECK(p.read_word(0x80000400, &word));
    CHECK_EQ(word, 0x03E00008u);
}

TEST_MAIN_BEGIN
RUN(events_in_order);
RUN(devices);
RUN(strands);
RUN(program_file);
RUN(big_endian_program);
TEST_MAIN_END
