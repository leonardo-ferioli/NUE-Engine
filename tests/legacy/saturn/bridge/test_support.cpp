// What the tests of the Saturn's devices stand on: the rule of the 16-bit buses, the bus and the raster of saturn/support/test_bus.hpp.
#include "saturn/support/test_bus.hpp"
#include "nue_test.h"

#include <string>

using namespace nue::legacy;
using namespace nue::legacy::saturn;
using saturn::test::SaturnTestBus;
using saturn::test::TestRaster;

namespace {
class Halves final : public HalfDevice {
public:
    std::vector<uint32_t> written;                                 // address in the upper half (its low 16 bits), value in the lower one
    uint16_t read_half(uint32_t address, unsigned bytes) override { return bytes == 1 ? uint16_t(address & 0xFF) : uint16_t(address & 0xFFFF); }
    void write_half(uint32_t address, uint16_t value, unsigned) override { written.push_back(address << 16 | value); }
};
class Log final : public RasterListener {
public:
    std::string text;
    unsigned begun = 0, blanks = 0, changes = 0;
    void line_begins(unsigned) override { ++begun; }
    void hblank_in(unsigned) override { ++blanks; }
    void vblank_in() override { text += 'i'; at_in = begun; }
    void vblank_out() override { text += 'o'; at_out = begun; }
    void clock_changed() override { ++changes; }
    unsigned at_in = 0, at_out = 0;
};
}  // namespace

TEST_CASE(four_bytes_are_two_halves) {
    SaturnTestBus bus;
    Halves device;
    bus.devices.add(0x05C00000, 0x100, device, "device");
    bus.write(0x05C00010, 0x11112222, 4);
    CHECK_EQ(device.written.size(), size_t(2));
    CHECK_EQ(device.written[0], 0x00101111u);
    CHECK_EQ(device.written[1], 0x00122222u);
    CHECK_EQ(bus.read(0x05C00020, 4), uint64_t(0x00200022));
    CHECK_EQ(bus.read(0x05C00021, 1), uint64_t(0x21));
    // A transfer from work memory: units of two bytes, and the odd one at the end.
    device.written.clear();
    for (uint32_t i = 0; i < 5; ++i) bus.write(kHighRam + i, i + 1, 1);
    const uint8_t* from = bus.memory(kHighRam, 5);
    CHECK(from != nullptr);
    bus.write_block(0x05C00000, from, 5);
    CHECK_EQ(device.written.size(), size_t(3));
    CHECK_EQ(device.written[0], 0x00000102u);
    CHECK_EQ(device.written[2], 0x00040005u);
    uint8_t back[4] = {};
    bus.read_block(0x05C00042, back, 4);
    CHECK_EQ(machine::load_be<uint32_t>(back), 0x00420044u);
}

TEST_CASE(a_frame_of_the_test) {
    SaturnTestBus bus;
    TestRaster raster(bus);
    Log log;
    raster.add(log);
    unsigned events = 0;
    machine::Event late([&](uint64_t) { ++events; });
    bus.clock().at(late, 1000);
    raster.until(1);
    CHECK_EQ(bus.now(), uint64_t(1708));
    CHECK_EQ(events, 1u);
    raster.frame_done();
    CHECK_EQ(bus.now(), uint64_t(1708) * 263);
    CHECK_EQ(raster.frame(), uint64_t(1));
    CHECK_STR(log.text.c_str(), "io");
    CHECK_EQ(log.at_in, 225u);                                     // line 224 has begun
    CHECK_EQ(log.at_out, 263u);
    CHECK_EQ(log.blanks, 263u);
    raster.set_mode({true, 240, false});
    raster.until(1);
    CHECK_EQ(raster.cycles_per_line(), 1820u);
    CHECK(!raster.in_vblank());
    raster.until(240);
    CHECK(raster.in_vblank());
    bus.processor = 1;
    CHECK_EQ(bus.cpu(), 1u);
}

TEST_MAIN_BEGIN
RUN(four_bytes_are_two_halves);
RUN(a_frame_of_the_test);
TEST_MAIN_END
