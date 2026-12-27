#include "av/modes.hpp"

namespace nue::legacy::xbox::system::av {
namespace {
struct Timing { uint8_t number; uint16_t width, height; uint8_t refresh; bool interlaced; };
constexpr Timing kTelevision[] = {
    {0x01, 640, 480, 60, true},    {0x02, 720, 480, 60, true},   {0x03, 640, 480, 50, true},  {0x04, 720, 480, 50, true},  {0x05, 640, 576, 50, true}, {0x06, 720, 576, 50, true},
    {0x07, 640, 480, 60, false},   {0x08, 720, 480, 60, false},  {0x0A, 1280, 720, 60, false}, {0x0C, 1920, 1080, 60, true},
    {0x0D, 640, 480, 60, true},    {0x0E, 640, 480, 50, true},   {0x0F, 640, 480, 60, false}, {0x10, 640, 576, 50, true},        // with square pixels
};
constexpr Timing kMonitor[] = {{0x06, 640, 480, 60, false}, {0x03, 800, 600, 60, false}, {0x04, 1024, 768, 60, false}};
}  // namespace

bool describe(uint32_t word, Mode& mode) {
    mode = {};
    if (word == 0) return true;                             // off
    const uint8_t timing = uint8_t(word >> 8);
    const auto find = [&](const auto& table) {
        for (const Timing& t : table) {
            if (t.number != timing) continue;
            mode = {t.width, t.height, t.refresh, t.interlaced, (word >> 28 & 1) != 0 || t.width >= 1280};
            return true;
        }
        return false;
    };
    return word >> 30 == 3 ? find(kMonitor) : find(kTelevision);
}

}  // namespace nue::legacy::xbox::system::av
