// The machine without interrupts: memory in its three views, devices as guest code reaches them, the machine's own registers, coprocessor 0, the isolated cache, entering a function in its middle, and what stops.
#include "bridge_support.hpp"

using namespace bridge_test;

TEST_CASE(memory) {
    const std::unique_ptr<Machine> owner = make_machine();
    Machine& m = *owner;
    CHECK(m.memory(0, ps1::kRamBytes) == m.base());
    CHECK(m.memory(0x7FFFFC, 4) != nullptr && m.memory(0x7FFFFE, 4) == nullptr);                 // up to the end of the mirrors
    CHECK(m.memory(ps1::kScratchpad, ps1::kScratchpadBytes) == m.base() + ps1::kScratchpad);
    CHECK(m.memory(ps1::kRom, ps1::kRomBytes) != nullptr);
    CHECK(m.memory(0x1F801070, 4) == nullptr && m.memory(0x1FBFFFFC, 8) == nullptr && m.memory(0x20000000, 1) == nullptr);
    CHECK(m.memory(0x1F000004, 1) && *m.memory(0x1F000004, 1) == 0xFF && *m.memory(0x1F000084, 1) == 0xFF);        // where a cartridge would have its name
    CHECK_EQ(mips::lo32(m.context().r[29]), 0x801FFF00u);
    CHECK(m.context().services[ps1::kMachine] == &m);

    // The fields of the ROM, at the addresses that psx-spx gives
    const uint8_t* rom = m.memory(ps1::kRom, ps1::kRomBytes);
    CHECK_EQ((mips::load_guest<uint32_t, false>(rom + 0x100)), 0x19951204u);
    CHECK_EQ((mips::load_guest<uint32_t, false>(rom + 0x104)), 3u);
    CHECK(std::strlen(reinterpret_cast<const char*>(rom + 0x108)) > 0);
    CHECK(!std::memcmp(rom + 0x7FF32, "System ROM Version ", 19));
    CHECK_EQ(int(rom[0x7FF52]), int('A'));
    CHECK_EQ(int(rom[0x7FF53]), 0);
    m.set_region('E');
    CHECK_EQ(int(rom[0x7FF52]), int('E'));
}

TEST_CASE(views_of_memory) {
    Console c;
    for (const uint32_t view : {0x00000000u, 0x80000000u, 0xA0000000u}) {
        c.call("poke", view | 0x30000, view | 1);
        for (const uint32_t other : {0x00000000u, 0x80000000u, 0xA0000000u}) CHECK_EQ(c.call("peek", other | 0x30000), view | 1);
    }
    c.call("poke", 0x1F8003FCu, 0x5C5Cu);
    CHECK_EQ(c.call("peek", 0x9F8003FCu), 0x5C5Cu);
    CHECK_EQ(c.call("peek", 0xBFC00100u), 0x19951204u);
    // Not as on the console: an access to a mirror does not fault, and reaches other bytes.
    c.call("poke", 0x80230000u, 77);
    CHECK_EQ(c.call("peek", 0x80230000u), 77u);
    CHECK_EQ(c.call("peek", 0x80030000u), 0xA0000001u);
}

namespace {
struct Access { uint32_t address; uint64_t value; unsigned bytes; bool write; };
struct Recorder final : mips::Device {
    std::vector<Access> seen;
    uint64_t read(uint32_t address, unsigned bytes) override {
        seen.push_back({address, 0, bytes, false});
        return bytes == 1 ? 0x80 : bytes == 2 ? 0x8182 : 0x83848586;
    }
    void write(uint32_t address, uint64_t value, unsigned bytes) override { seen.push_back({address, value, bytes, true}); }
};
bool is(const Access& a, uint32_t address, uint64_t value, unsigned bytes, bool write) { return a.address == address && a.value == value && a.bytes == bytes && a.write == write; }
}  // namespace

TEST_CASE(devices) {
    Console c;
    Recorder device;
    c.machine.devices().add(0x1F801800, 0x680, device, "test");
    c.call("store_known", 0x89ABCDEFu);                                      // constant addresses, in the views of 0, 0x80000000 and 0xA0000000
    CHECK_EQ(device.seen.size(), size_t(3));
    if (device.seen.size() == 3) {
        CHECK(is(device.seen[0], 0x1F801800, 0xEF, 1, true));
        CHECK(is(device.seen[1], 0x1F801DAA, 0xCDEF, 2, true));
        CHECK(is(device.seen[2], 0x1F801814, 0x89ABCDEF, 4, true));
    }
    CHECK_EQ(c.call("peek", 0xFFFE0130u), 0x89ABCDEFu);                      // the fourth one: cache control, which has no other view

    device.seen.clear();
    for (const uint32_t view : {0x00000000u, 0x80000000u, 0xA0000000u}) c.call("store_all", view | 0x1F801820, 0x89ABCDEFu);        // through a pointer
    CHECK_EQ(device.seen.size(), size_t(9));
    for (size_t n = 0; n + 3 <= device.seen.size(); n += 3) CHECK(is(device.seen[n], 0x1F801820, 0xEF, 1, true) && is(device.seen[n + 1], 0x1F801822, 0xCDEF, 2, true) && is(device.seen[n + 2], 0x1F801824, 0x89ABCDEF, 4, true));

    device.seen.clear();
    c.call("load_all", 0xBF801820u);
    CHECK_EQ(device.seen.size(), size_t(3));
    if (device.seen.size() == 3) CHECK(is(device.seen[0], 0x1F801820, 0, 1, false) && is(device.seen[1], 0x1F801822, 0, 2, false) && is(device.seen[2], 0x1F801824, 0, 4, false));
    const Context& ctx = c.machine.context();
    CHECK(mips::lo32(ctx.r[2]) == 0xFFFFFF80 && mips::lo32(ctx.r[3]) == 0x8182 && mips::lo32(ctx.r[8]) == 0x83848586);

    // Nobody there: 0, and somebody hears of it. The second expansion port is empty, and an empty port reads as ones.
    std::vector<Access> nobody;
    c.machine.devices().unclaimed = [&](uint32_t address, uint64_t value, unsigned bytes, bool write) { nobody.push_back({address, value, bytes, write}); };
    c.call("poke", 0x1F801FF0u, 5);
    CHECK_EQ(c.call("peek", 0x1F801FF0u), 0u);
    CHECK_EQ(nobody.size(), size_t(2));
    if (nobody.size() == 2) CHECK(is(nobody[0], 0x1F801FF0, 5, 4, true) && is(nobody[1], 0x1F801FF0, 0, 4, false));
    CHECK_EQ(c.call("peek", 0x1F802020u), 0xFFFFFFFFu);
}

TEST_CASE(own_registers) {
    const std::unique_ptr<Machine> owner = make_machine();
    Machine& m = *owner;
    Context& ctx = m.context();
    const auto read = [&](uint32_t address, unsigned bytes) { return uint32_t(m.device_read(ctx, address, bytes)); };
    const auto write = [&](uint32_t address, uint32_t v, unsigned bytes) { m.device_write(ctx, address, v, bytes); };
    // I_MASK has eleven bits: what a console gives back after 0x12345678 (ps1-tests, cpu/io-access-bitwidth), whose upper half is what was on the bus
    write(0x1F801074, 0x12345678, 4);
    CHECK_EQ(read(0x1F801074, 4) & 0xFFFF, 0x678u);
    write(0x1F801074, 0, 4);
    write(0x1F801074, 0x5678, 2);
    CHECK_EQ(read(0x1F801074, 2), 0x678u);
    CHECK_EQ(read(0x1F801074, 1), 0x78u);
    CHECK_EQ(m.irq_mask(), 0x678u);
    write(0x1F801076, 0xFFFF, 2);
    CHECK_EQ(m.irq_mask(), 0x678u);

    // I_STAT: lines come in, a zero takes them away and a one leaves them
    for (const unsigned line : {ps1::kIrqVBlank, ps1::kIrqCdrom, ps1::kIrqSpu}) m.raise(line);
    CHECK_EQ(read(0x1F801070, 4), 0x205u);
    write(0x1F801070, 0xFFFB, 2);
    CHECK_EQ(read(0x1F801070, 2), 0x201u);
    write(0x1F801070, 0xFFFFFFFE, 4);
    CHECK_EQ(m.irq_status(), 0x200u);
    CHECK_EQ(m.pending(), 0x200u);
    write(0x1F801070, 0, 1);                                                 // only its lower byte
    CHECK_EQ(m.irq_status(), 0x200u);

    CHECK_EQ(read(0x1F801000, 4), 0x1F000000u);
    CHECK_EQ(read(0x1F801020, 4), 0x00031125u);
    write(0x1F801014, 0x220931E1, 4);
    CHECK_EQ(read(0x1F801014, 4), 0x220931E1u);
    CHECK_EQ(read(0x1F801016, 2), 0x2209u);
    CHECK_EQ(read(0x1F801018, 4), 0x00020843u);
    CHECK_EQ(read(0x1F801060, 4), 0xB88u);
    CHECK_EQ(read(0xFFFE0130, 4), 0x1E988u);
    write(0xFFFE0130, 0x1E90C, 4);
    CHECK_EQ(read(0xFFFE0130, 4), 0x1E90Cu);
}

TEST_CASE(coprocessor_0) {
    Console c;
    Context& ctx = c.machine.context();
    CHECK_EQ(c.call("debug_registers", 0x1234u, 0xFFFF5678u), 0x1234u);      // protections keep their keys there
    CHECK_EQ(mips::lo32(ctx.r[3]), 0xFFFF5678u);
    ctx.cop0_status = 0;
    ctx.cop0_cause = 0x420;                                                  // bit 10 is not kept: it is the line itself
    CHECK_EQ(c.call("cause_and_id"), 0x20u);
    CHECK_EQ(mips::lo32(ctx.r[3]), 2u);
    c.machine.set_irq_mask(1);
    c.machine.raise(0);
    CHECK_EQ(c.call("cause_and_id"), 0x420u);
    c.machine.acknowledge(0);
    CHECK_EQ(c.call("cause_and_id"), 0x20u);
    c.machine.cop0_write(ctx, 13, 0xFFFFFFFF);                               // only the two bits for software
    CHECK_EQ(ctx.cop0_cause & ~0x400u, 0x320u);
    ctx.cop0_epc = 5;
    c.machine.cop0_write(ctx, 14, 6);
    CHECK_EQ(uint32_t(c.machine.cop0_read(ctx, 14)), 5u);
    CHECK_EQ(uint32_t(c.machine.cop0_read(ctx, 32)), 0u);

    // The pairs of the status register, by the description of rfe: 2 and 3 to 0 and 1, 4 and 5 to 2 and 3, 4 and 5 stay
    CHECK_EQ(ps1::status_popped(0x40000424), 0x40000429u);
    CHECK_EQ(ps1::status_pushed(0x40000409), 0x40000424u);
    CHECK_EQ(ps1::status_popped(ps1::status_pushed(0x401)), 0x401u);
}

TEST_CASE(isolated_cache) {
    Console c;
    const auto pattern = [](uint32_t at) { return at * 0x01000193u ^ 0x5A5A5A5Au; };
    for (uint32_t at = 0; at < 0x2000; at += 4) c.word(at, pattern(at));
    CHECK_EQ(c.call("flush_by_hand"), 0u);
    uint32_t wrong = 0;
    for (uint32_t at = 0; at < 0x2000; at += 4) wrong += c.word(at) != pattern(at);
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(c.machine.context().cop0_status, kEnabled);
    // And stores reach memory again
    c.call("poke", 0x80000010u, 1);
    CHECK_EQ(c.word(0x10), 1u);
}

TEST_CASE(entering_a_function_in_its_middle) {
    Console c;
    CHECK_EQ(c.call("call_through", c["later"], 3), 103u);
    CHECK_EQ(c.call("call_through", c["later"] + 4, 3), 10u);                // a label: `jalr` arrives at Host::missing, which finds the function around it
    CHECK_EQ(c.call("call_through", (c["later"] + 4) | 0x20000000, 3), 10u);
    mips::set32(c.machine.context().r[2], 40);
    CHECK_EQ(c.machine.call<uint32_t>(c["later"] + 4, 0u, 2u), 42u);
}

TEST_CASE(what_stops) {
    const std::unique_ptr<Machine> owner = make_machine();
    Machine& m = *owner;
    Context& ctx = m.context();
    says(stops([&] { m.call(0x80123450); }), "80123450");
    says(stops([&] { m.call(0x80123450); }), "zeros");
    says(stops([&] { m.call(0x80123452); }), "no address of an instruction");
    says(stops([&] { m.call(0x80900000); }), "no memory");
    mips::store_memory<ps1::Memory, uint32_t>(m.base(), 0x80123450, 0x03E00008);
    says(stops([&] { m.call(0x80123450); }), "03E00008 00000000");
    mips::set32(ctx.r[9], 0x3F);
    says(stops([&] { m.call(0xA0); }), "function 3F of the kernel's table A");
    says(stops([&] { m.syscall(ctx, m.base(), 0x80010000, 0); }), "no kernel");
    says(stops([&] { m.breakpoint(ctx, m.base(), 0x80010000, 7); }), "no kernel");
    says(stops([&] { m.cop0(ctx, m.base(), 0x80010000, 0x42000002); }), "42000002");
    says(stops([&] { m.poll(ctx, true); }), "never comes");
    m.set_irq_mask(1);
    m.raise(0);
    ctx.cop0_status = kEnabled;
    says(stops([&] { m.poll(ctx); }), "no kernel");

    Console c;                                                               // inside recompiled code, between two labels
    says(stops([&] { c.machine.call(c["later"] + 8); }), "in .text");
}

TEST_MAIN_BEGIN
RUN(memory);
RUN(views_of_memory);
RUN(devices);
RUN(own_registers);
RUN(coprocessor_0);
RUN(isolated_cache);
RUN(entering_a_function_in_its_middle);
RUN(what_stops);
TEST_MAIN_END
