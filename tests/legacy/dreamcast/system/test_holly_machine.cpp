// Holly in the console's machine instead of the bus of the other tests: addresses as programs write them, lines that come back through the machine, and main memory as it is there. No guest code runs; the test
// writes the registers and lets the clock go from event to event. The last ones have the other half of the module as well: the devices on the processor's chip, with the real channel 2, and the controller over both.
#include "holly_support.hpp"

#include "nue_legacy/dreamcast/bridge/machine.hpp"
#include "nue_legacy/dreamcast/system/holly_clock.hpp"
#include "nue_legacy/dreamcast/system/interrupts.hpp"
#include "nue_legacy/dreamcast/system/onchip.hpp"

#include <memory>

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
namespace sh = nue::legacy::sh;

namespace {

// The console's controller, without the devices on the processor's chip.
class Controller final : public sh::InterruptController {
public:
    explicit Controller(system::InterruptPart& part) : part_(part) {}
    void raise(unsigned line) override { part_.raise(line); }
    void lower(unsigned line) override { part_.lower(line); }
    sh::Interrupt pending(unsigned) override { return part_.pending(); }
    void accepted(unsigned, const sh::Interrupt& interrupt) override { part_.accepted(interrupt); }

private:
    system::InterruptPart& part_;
};

class Pad final : public MapleBus {
public:
    uint32_t exchange(unsigned port, const uint32_t* frame, uint32_t words, uint32_t reply[256]) override {
        if (port || words != 1 || frame[0] != 0x00002001) return 0;
        reply[0] = 0x1C002005;
        reply[1] = 0x01000000;
        return 2;
    }
};

struct Console {
    explicit Console(std::unique_ptr<Machine> made) : machine(std::move(made)), holly(*machine, one_cycle_a_byte()), controller(holly), sound(*machine), accelerator(*machine) {
        machine->devices().add(0x005F6800, 0x1500, holly, "Holly");
        machine->devices().add(0x00800000, 0x00800000, sound, "sound memory");
        machine->devices().add(0x10000000, 0x04000000, accelerator, "tile accelerator");
        machine->set_interrupts(&controller);
        holly.set_channel2(&chip);
        holly.set_maple(&pad);
        std::vector<uint8_t> bytes(0x20000);
        for (uint32_t i = 0; i < bytes.size(); ++i) bytes[i] = pattern(i);
        machine->write_block(0x0CFF0000, bytes.data(), uint32_t(bytes.size()));                // up to the end of memory, and on from its beginning
    }
    std::unique_ptr<Machine> machine;
    system::Holly holly;
    Controller controller;
    Recorder sound, accelerator;
    ChipChannel2 chip;
    Pad pad;

    uint32_t get(uint32_t low) { return uint32_t(machine->read(0xA05F0000u | low, 4)); }
    void set(uint32_t low, uint32_t value) { machine->write(0xA05F0000u | low, value, 4); }
    void wait() {
        const uint64_t end = machine->now() + 10000000;
        while (machine->clock().next() <= end) machine->clock().skip();
    }
};

}  // namespace

TEST_CASE(polygons_across_the_end_of_memory) {
    Console c(Machine::create(nullptr));
    c.set(0x6920, 1u << kCh2DmaDone);
    c.chip.from = 0x0CFF8000;
    c.set(0x6800, 0x10000000);
    c.set(0x6804, 0x10000);
    c.set(0x6808, 1);
    CHECK_EQ(c.holly.pending().level, 0u);
    c.wait();
    CHECK_EQ(c.get(0x6900), 1u << 19);
    CHECK_EQ(c.holly.pending().level, 4u);
    CHECK_EQ(c.holly.pending().code, 0x360u);
    CHECK(c.accelerator.at_one_address(0x10000000));
    CHECK(c.accelerator.all() == given_from(0x8000, 0x10000));
    c.set(0x6900, 1u << 19);
    CHECK_EQ(c.holly.pending().level, 0u);
}

TEST_CASE(sound_both_ways) {
    Console c(Machine::create(nullptr));
    c.set(0x7800, 0xA0801000);                                     // libraries give the addresses as they use them
    c.set(0x7804, 0x8CFF0000);
    c.set(0x7808, 0x80000000 | 0x4000);
    c.set(0x780C, 0);
    c.set(0x7810, 5);
    c.set(0x7814, 1);
    c.set(0x7818, 1);
    c.wait();
    CHECK_EQ(c.get(0x6900), 1u << 15);
    CHECK(c.sound.in_a_row(0x00801000));
    CHECK(c.sound.all() == given_from(0, 0x4000));
    c.set(0x6900, 1u << 15);
    c.set(0x7800, 0xA0900000);
    c.set(0x7804, 0x8C200000);
    c.set(0x7808, 0x80000000 | 0x1000);
    c.set(0x780C, 1);
    c.set(0x7814, 1);
    c.set(0x7818, 1);
    c.wait();
    CHECK_EQ(c.get(0x6900), 1u << 15);
    std::vector<uint8_t> there(0x1000);
    c.machine->read_block(0x0C200000, there.data(), 0x1000);
    CHECK(there == given_from(0x00900000, 0x1000));
}

TEST_CASE(a_controller) {
    Console c(Machine::create(nullptr));
    const uint32_t list[] = {0, 0x8C201000, 0x00002001, 0x80010000, 0x8C201400, 0x00002001};
    for (uint32_t i = 0; i < 6; ++i) c.machine->write(0x8C200800 + 4 * i, list[i], 4);
    c.set(0x6C04, 0x8C200800);
    c.set(0x6C14, 1);
    c.set(0x6C18, 1);
    c.wait();
    CHECK_EQ(c.get(0x6900), 1u << 12);
    CHECK_EQ(c.machine->read(0x8C201000, 4), uint64_t(0x1C002005));
    CHECK_EQ(c.machine->read(0x8C201004, 4), uint64_t(0x01000000));
    CHECK_EQ(c.machine->read(0x8C201400, 4), uint64_t(0xFFFFFFFF));
}

TEST_CASE(the_clock) {
    auto machine = Machine::create(nullptr);
    system::SoundChipClock clock(*machine, 0x12345678);
    machine->devices().add(0x00710000, 0xC, clock, "clock");
    CHECK_EQ(machine->read(0xA0710000, 4), uint64_t(0x1234));
    CHECK_EQ(machine->read(0xA0710004, 4), uint64_t(0x5678));
    machine->clock().spend(kClock * 2);
    CHECK_EQ(machine->read(0xA0710004, 4), uint64_t(0x567A));
}

// The way a library sends a frame: channel 2 set up on the chip, then Holly told where to and how much. The registers of both halves, and what the processor is told.
TEST_CASE(with_the_real_channel) {
    constexpr uint32_t kSource = 0xFFA00020, kCount = 0xFFA00028, kControl = 0xFFA0002C, kOperation = 0xFFA00040, kIntevt = 0xFF000028;
    Console c(Machine::create(nullptr));
    system::OnChip chip(*c.machine);
    system::Interrupts interrupts(c.holly, chip);
    c.machine->onchip().add(0xFF000000, 0x01000000, chip, "SH7091");
    c.machine->set_interrupts(&interrupts);
    c.holly.set_channel2(&chip);
    const auto on_chip = [&](uint32_t address) { return uint32_t(c.machine->read(address, 4)); };
    const auto send = [&](uint32_t from) {
        c.machine->write(kControl, 0, 4);
        c.machine->write(kSource, from, 4);
        c.machine->write(kCount, 0x2000 / 32, 4);
        c.machine->write(kControl, 0x12C1, 4);
        c.set(0x6800, 0x10000000);
        c.set(0x6804, 0x2000);
        c.set(0x6808, 1);
    };
    c.set(0x6930, 1u << kCh2DmaDone);

    c.machine->write(kOperation, 0, 4);                            // the whole controller is off: refused
    send(0x8CFF0000);
    c.wait();
    CHECK_EQ(c.get(0x6808), 0u);
    CHECK_EQ(c.get(0x6900), 0u);
    CHECK(c.accelerator.blocks.empty());

    c.machine->write(kOperation, 0x8201, 4);
    send(0x8CFF0000);
    CHECK_EQ(c.get(0x6808), 1u);
    CHECK_EQ(on_chip(kControl) & 2, 0u);                           // not over
    c.wait();
    CHECK(c.accelerator.at_one_address(0x10000000));
    CHECK(c.accelerator.all() == given_from(0, 0x2000));
    CHECK_EQ(c.get(0x6808), 0u);
    CHECK_EQ(on_chip(kCount), 0u);
    CHECK_EQ(on_chip(kControl) & 2, 2u);
    CHECK_EQ(on_chip(kSource) & 0x1FFFFFFFu, 0x0CFF2000u);

    const sh::Interrupt i = interrupts.pending(0);
    CHECK_EQ(i.level, 6u);
    CHECK_EQ(i.code, 0x320u);
    CHECK_EQ(i.source, unsigned(kCh2DmaDone));
    interrupts.accepted(0, i);
    CHECK_EQ(on_chip(kIntevt), 0x320u);
    c.set(0x6900, 1u << kCh2DmaDone);
    CHECK_EQ(interrupts.pending(0).level, 0u);

    c.accelerator.blocks.clear();                                  // and the next one
    send(0x8CFF4000);
    c.wait();
    CHECK(c.accelerator.all() == given_from(0x4000, 0x2000));
    c.machine->set_interrupts(nullptr);
}

int main() {
    std::string why;
    if (!Machine::create(&why)) {
        std::printf("skipped: %s\n", why.c_str());
        return 77;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::set_terminate(nue_test::on_terminate);
    RUN(polygons_across_the_end_of_memory);
    RUN(sound_both_ways);
    RUN(a_controller);
    RUN(the_clock);
    RUN(with_the_real_channel);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
