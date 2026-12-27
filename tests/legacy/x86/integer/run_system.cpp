#include "run.hpp"

namespace integer_test {

void run_system(Run& r) {
    X86Context& c = r.ctx();
    Recorder& m = r.machine;
    CHECK_EQ(r.call("identify", {1}), 0x0383F9FFu);                  // a Pentium III on every host: SSE, and no SSE2 (bit 26)
    CHECK(c.eax.u32 == 0x0383F9FF && c.ecx.u32 == 0);
    r.call("elapsed");
    CHECK(c.edx.u32 == 0);                                           // the clock does not go back, and not by minutes
    m.port_value = 0x12345678;
    CHECK_EQ(r.call("timer"), 0x12345678u);
    CHECK_EQ(m.in_port, 0x8008u);
    CHECK_EQ(r.call("ports"), 0xFFFF5678u);                          // al, then ax: the upper half stays
    CHECK(m.in_port == 0x0CFC && m.out_port == 0x80 && m.out_value == 0xFFFF5678);
    CHECK_STR(m.heard.c_str(), "14");                                // a byte, then a word of 32 bits
    m.heard.clear();

    r.guest.put(kData, 5);
    r.call("critical", {kData});
    CHECK_EQ(r.guest.get(kData), 6u);
    CHECK_STR(m.heard.c_str(), "-+");
    r.call("disable");
    r.call("disable");
    c.pending.store(1);
    CHECK_EQ(m.turns, 0u);
    r.call("enable");
    CHECK_STR(m.heard.c_str(), "-+-+");
    CHECK(m.turns == 1 && c.pending.load() == 0);                    // what waited comes in there
    m.heard.clear();

    // a loop that waits for memory: the machine gets its turn at each round, and writes in the fourth
    r.guest.put(kData, 0);
    m.turns = 0;
    m.writes_at_turn = 4;
    m.turn_value = kData;
    c.pending.store(1);
    CHECK_EQ(r.call("waits", {kData}), 0x55u);
    CHECK_EQ(m.turns, 4u);

    CHECK_EQ(r.call("print", {0x1234}), 7u);
    CHECK(m.vector == 0x2D && c.ecx.u32 == 0x1234);
    CHECK_EQ(r.stops("breakpoint"), r.guest.labels.at("breakpoint"));
    CHECK_EQ(m.vector, 3u);
    m.vector = 0;
    CHECK_EQ(r.call("checked_add", {0x7FFFFFFE, 1}), 0x7FFFFFFFu);
    CHECK_EQ(m.vector, 0u);
    CHECK_EQ(r.call("checked_add", {0x7FFFFFFF, 1}), 0x80000000u);
    CHECK_EQ(m.vector, 4u);
    r.guest.put(kData, uint32_t(-5));
    r.guest.put(kData + 4, 5);
    m.vector = 0;
    r.call("bounded", {uint32_t(-5), kData});
    r.call("bounded", {5, kData});
    CHECK_EQ(m.vector, 0u);
    r.call("bounded", {6, kData});
    CHECK_EQ(m.vector, 5u);
    CHECK_EQ(r.stops("undefined"), r.guest.labels.at("undefined"));

    CHECK_EQ(r.call("control_registers"), 0u);
    CHECK(m.privileges.find("mov eax, cr0;mov cr3, eax;mov dr7, eax;wbinvd;invlpg ") == 0);
    m.privileges.clear();
    CHECK_EQ(r.call("model_register", {0x1B}), 0x1Cu);               // the machine's answer; edx is 0
    CHECK_EQ(c.edx.u32, 0u);
    CHECK_STR(m.privileges.c_str(), "rdmsr;");
    r.guest.put(kData, 0xFFFFFFFF);
    r.guest.put(kData + 4, 0xFFFFFFFF);
    const uint32_t status = r.call("tables", {kData});
    CHECK((status & 1) == 1 && r.guest.get(kData) == 0 && r.guest.get(kData + 4) == 0);

    // hardware: whole registers one after the other, through the same instructions that move memory
    CHECK(m.accesses.empty());
    for (uint32_t n = 0; n < 4; ++n) r.guest.put(kData + 4 * n, 0x01010101 * (n + 1));
    CHECK_EQ(r.call("hardware_copy", {0xFD000008, kData, 4}), 0xFD000018u);
    CHECK_EQ(m.accesses.size(), size_t(8));
    for (uint32_t n = 0; n < 4; ++n) CHECK(m.accesses[2 * n] == 0xFD000008 + 4 * n && m.accesses[2 * n + 1] == 4 && m.hardware[2 + n] == 0x01010101 * (n + 1));
    m.hardware[3] = 0xDEADBEEF;
    r.call("hardware_copy", {kData + 0x20, 0xFD000008, 2});
    CHECK_EQ(r.guest.get(kData + 0x24), 0xDEADBEEFu);
    CHECK_EQ(r.call("hardware_fill", {0xFD000040, 0x77, 3}), 0xFD00004Cu);
    CHECK(m.hardware[16] == 0x77 && m.hardware[18] == 0x77 && m.hardware[19] == 0);
}

}  // namespace integer_test
