// Where memory and devices are on the console of each processor, for addresses that are known when the code is written. The same ranges as the consoles' Memory::is_device (include/nue_legacy/<console>/<console>.hpp;
// the test tool_emit compares them): there every access of unknown address is tested against them, here an access whose address is known goes straight to the right place. What neither line covers keeps the test.
#include "emit/unit.hpp"

namespace nue::legacy::mips::recomp {

namespace {
struct Row { Profile profile; Place place; uint32_t mask, begin, bytes; };      // (address & mask) in [begin, begin + bytes). The first row that fits counts
constexpr Row kRows[] = {
    // PlayStation: the devices in the three views of the address space, the cache control register; main memory and the scratchpad
    {Profile::r3000a, Place::device, 0x1FFFFFFF, 0x1F801000, 0x00002000},
    {Profile::r3000a, Place::device, 0xFFFFFFFF, 0xFFFE0000, 0x00020000},
    {Profile::r3000a, Place::memory, 0x5FFFFFFF, 0x00000000, 0x00200000},
    {Profile::r3000a, Place::memory, 0x7FFFFFFF, 0x1F800000, 0x00000400},
    // PlayStation 2, I/O processor
    {Profile::iop, Place::device, 0x1FFFFFFF, 0x10000000, 0x10000000},
    {Profile::iop, Place::memory, 0x5FFFFFFF, 0x00000000, 0x00200000},
    // PlayStation 2, Emotion Engine: the DMA controller, timers, GIF, VIF, IPU; the Graphics Synthesizer; main memory in its five views; the scratchpad
    {Profile::r5900, Place::device, 0x5FFFFFFF, 0x10000000, 0x00010000},
    {Profile::r5900, Place::device, 0x5FFFFFFF, 0x12000000, 0x00002000},
    {Profile::r5900, Place::memory, 0x5FFFFFFF, 0x00000000, 0x02000000},
    {Profile::r5900, Place::memory, 0xFFFFFFFF, 0x30000000, 0x02000000},
    {Profile::r5900, Place::memory, 0xFFFFFFFF, 0x70000000, 0x00004000},
    // Nintendo 64: everything from the signal processor's registers to the serial interface; main memory and the signal processor's memories, in the two views that go through no table
    {Profile::vr4300, Place::device, 0x1FFFFFFF, 0x04040000, 0x00FC0000},
    {Profile::vr4300, Place::memory, 0xDFFFFFFF, 0x80000000, 0x00800000},
    {Profile::vr4300, Place::memory, 0xDFFFFFFF, 0x84000000, 0x00002000},
    // PSP: a program touches no device
};
}  // namespace

Place place_of(Profile profile, uint32_t address) {
    for (const Row& r : kRows) if (r.profile == profile && (address & r.mask) - r.begin < r.bytes) return r.place;
    return Place::anywhere;
}

}  // namespace nue::legacy::mips::recomp
