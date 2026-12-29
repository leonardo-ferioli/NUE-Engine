#include "work_area.hpp"

#include "nue_legacy/machine/endian.hpp"

#include <cstring>

namespace nue::legacy::dreamcast::system::bootrom {

namespace {

struct Word { uint32_t at, value; };
constexpr Word kVectors[] = {{0xB0, kSystemInformation}, {0xB4, kFontService}, {0xB8, kFlashService}, {0xBC, kDiscService}, {0xC0, kDiscServiceInside}, {0xE0, kSystemService}};
constexpr Word kWords[] = {
    {0x00, 0x00090009}, {0x04, 0x001B0009}, {0x08, 0x0009AFFD},    // sleep, and again: where a program that has ended would wait
    {0x10, 0x00090009}, {0x14, 0x0009002B},                        // the debug handler: rte
    {0x18, 0x00090009}, {0x1C, 0x0009000B},                        // rts
    {0x64, 0x8C008100},                                            // the contents that the disc's description has
    {0xA0, 0x00000000}, {0xA4, 0xA0100000}, {0xA8, 0xA0200000}, {0xAC, 0xA05F7000},              // where the ROM finds itself: ROM, font, flash memory, disc drive
};

// What the sum goes over: signed halfwords by their number from 0x8C0010F0 on.
constexpr uint32_t kSumBase = 0x10F0;
constexpr int32_t kSumStart = -444463;
struct Stretch { uint32_t begin, end; int32_t sign; };
constexpr Stretch kSum[] = {{0, 10, -1}, {247, 250, 1}, {1088, 1099, -1}, {4162, 4260, 1}};

int32_t half(const uint8_t* low, uint32_t number) { return machine::load_le<int16_t>(low + kSumBase + 2 * number); }
int32_t stretch(const uint8_t* low, const Stretch& s) {
    int32_t sum = 0;
    for (uint32_t i = s.begin; i < s.end; ++i) sum += half(low, i);
    return s.sign * sum;
}

}  // namespace

void write_vectors(uint8_t* low) { for (const Word& w : kVectors) machine::store_le(low + w.at, w.value); }

void write_identity(uint8_t* low, const Flash& flash) {
    uint8_t* id = low + (kConsoleId & (kWorkAreaBytes - 1));
    std::memset(id, 0, 16);
    flash.fetch(0x1A056, id, 8);
    flash.fetch(0x1A000, id + 8, 5);
    uint8_t settings[Flash::kBlockData];
    if (flash.last_block(Flash::kSettings, 5, settings)) std::memcpy(id + 16, settings, 8);
}

int32_t work_area_sum(const uint8_t* low) {
    int32_t sum = kSumStart;
    for (const Stretch& s : kSum) sum += stretch(low, s);
    return sum;
}

void write_work_area(uint8_t* low, const Flash& flash) {
    std::memset(low, 0xFF, kWorkAreaBytes);
    for (const Word& w : kWords) machine::store_le(low + w.at, w.value);
    low[0x2C] = 0x16;
    machine::store_le(low + 0x90, uint16_t(0));
    machine::store_le(low + 0x92, int16_t(-128));
    write_vectors(low);
    write_identity(low, flash);

    // The last stretch of the sum is code of the ROM. Here it is whatever makes the sum come out.
    const Stretch& last = kSum[3];
    std::memset(low + kSumBase + 2 * last.begin, 0, 2 * (last.end - last.begin));
    const int32_t missing = -work_area_sum(low), count = int32_t(last.end - last.begin), each = missing / count, rest = missing % count;
    for (int32_t i = 0; i < count; ++i) machine::store_le(low + kSumBase + 2 * (last.begin + uint32_t(i)), int16_t(each + (i < rest ? 1 : i < -rest ? -1 : 0)));
}

}  // namespace nue::legacy::dreamcast::system::bootrom
