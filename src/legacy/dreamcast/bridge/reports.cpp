#include "reports.hpp"

namespace nue::legacy::dreamcast::bridge {

const char* area_name(uint32_t address) {
    struct Area { uint32_t begin, bytes; const char* name; };
    static constexpr Area areas[] = {                              // the first that fits
        {0x00000000, 0x00200000, "the boot ROM"},
        {0x00200000, 0x00020000, "the flash memory"},
        {0x005F7000, 0x00000100, "the disc drive"},
        {0x005F6800, 0x00001500, "the system bus"},
        {0x005F8000, 0x00002000, "the PowerVR2"},
        {0x00600000, 0x00100000, "the modem or network adapter"},
        {0x00700000, 0x00010000, "the sound chip"},
        {0x00710000, 0x00000010, "the clock"},
        {0x00800000, 0x00800000, "the sound memory"},
        {0x01000000, 0x01000000, "the expansion port"},
        {0x04000000, 0x04000000, "the video memory"},
        {0x0C000000, 0x04000000, "main memory"},
        {0x10000000, 0x04000000, "the tile accelerator"},
        {0x14000000, 0x04000000, "the expansion port"},
        {0xE0000000, 0x04000000, "the store queues"},
        {0xF0000000, 0x08000000, "the arrays of the caches"},
        {0xFC000000, 0x04000000, "the devices on the processor's chip"},
    };
    for (const Area& a : areas) if (address - a.begin < a.bytes) return a.name;
    return "where the console has nothing";
}

}  // namespace nue::legacy::dreamcast::bridge
