// What the boot ROM of the Dreamcast does for a program: the functions behind the six vectors in low memory, the work area that programs look at, and the few words of the ROM itself that some read. The ROM is not
// needed, and nothing of it is here.
//
//   Flash flash;  GdDrive drive(*machine);  drive.set_disc(disc.get());
//   BootRom rom(drive, flash);
//   rom.set_font(my_font);                                                 without one, letters are blank
//   rom.install(*machine);                                                 vectors, functions, work area, and the device at 0x00000000
//   machine->start(kProgram);
//
// Reading files is the largest part: a program sends a command, gets a number for it, lets the ROM work, and asks with the number until it hears that it is done (bootrom/README.md has the protocol). It takes the time that
// the drive takes. Guest functions that a program names for the end of a transfer are called where the ROM calls them: inside of the program's own call.
#pragma once

#include "nue_legacy/dreamcast/bridge/machine.hpp"
#include "nue_legacy/dreamcast/system/flash.hpp"
#include "nue_legacy/dreamcast/system/gdrom.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>

namespace nue::legacy::dreamcast::system {

struct BootRomSettings {
    // What the program hears when it asks for the version of the services for the disc. Libraries compare it, and use some functions only from 1.01 on.
    std::string version = "GDC Version 1.10 1999-03-31";
    // A CD whose description says "GD-ROM", as one that was made from a GD-ROM does, is told to be one: its last session is then the second area. Off: a CD is a CD.
    bool gd_rom_by_description = true;
    uint32_t sectors_at_once = 8;                                  // a long read comes to memory in pieces of so many
    uint32_t cycles_a_call = 500;                                  // of the processor, for each call of the disc's services: a program that asks in a loop until something has come sees time go by
    bool calls_after_pieces = true;                                // the function that a program names for pieces read by the processor is called after each but the last, as the console was seen to do it. False: never
};

// Where a program goes when it leaves.
enum class BootRomExit : uint8_t { reset, menu, cd_menu };

class BootRom {
public:
    // The first bytes that a font has: 288 narrow letters of 12x24, 7078 wide ones of 24x24, 129 pictures of 32x32, one bit for each dot, the first in the highest bit, rows without a gap.
    static constexpr uint32_t kNarrow = 288, kNarrowBytes = 36, kWide = 7078, kWideBytes = 72, kIcons = 129, kIconBytes = 128;
    static constexpr uint32_t kFontBytes = kNarrow * kNarrowBytes + kWide * kWideBytes + kIcons * kIconBytes;
    static constexpr uint32_t kFont = 0xA0100020;                  // where it is, as a program gets it

    BootRom(GdDrive& drive, Flash& flash, BootRomSettings settings = {});                       // both live as long as this
    ~BootRom();                                                    // before the machine
    BootRom(const BootRom&) = delete;
    BootRom& operator=(const BootRom&) = delete;

    // Low memory below the boot area of the disc is written; the program and its description may be there before or come after. Once for a machine, and again when it starts another program.
    void install(Machine& machine);
    void set_font(std::span<const uint8_t> font);                  // a copy of it. A shorter one leaves the rest blank. Any time
    // The program asked to leave. The action may start another program (Machine::start) or put another disc in; without one the machine stops.
    void on_exit(std::function<void(BootRomExit)> action);
    // Functions that programs called and that nobody knows, for a port's report.
    unsigned unknown_calls() const;

    struct Parts;                                                  // for the host functions
    Parts& parts() { return *parts_; }

private:
    std::unique_ptr<Parts> parts_;
};

}  // namespace nue::legacy::dreamcast::system
