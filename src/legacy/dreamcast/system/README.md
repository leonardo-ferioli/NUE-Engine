# Dreamcast: system

Holly (interrupts, transfers), the devices on the processor's chip, the services of the boot ROM, the disc drive, the flash memory.

Module `nue_legacy_dreamcast_system`, option `NUE_WITH_LEGACY_DREAMCAST_SYSTEM`, tests `nue_test_legacy_dreamcast_system_*`. What the console's modules agree on is in `include/nue_legacy/dreamcast/dreamcast.hpp`; the family is described in
[src/legacy/sh/README.md](../../sh/README.md).

| Folder | Class | What it is |
|---|---|---|
| [holly](holly/README.md) | `Holly`, `SoundChipClock` | events, masks and levels of the system bus; the transfers of channel 2, sorted lists, controllers, the disc, G2 and the PowerVR2; the clock that a battery keeps going |
| [onchip](onchip/README.md) | `OnChip`, `Interrupts` | timers, DMA controller, serial port, watchdog, caches, the cable's pins; the console's interrupt controller over both halves |
| [bootrom](bootrom/README.md) | `BootRom` | the functions that a program calls through low memory: files, music, settings, font, leaving |
| [gdrom](gdrom/README.md) | `GdDrive` | the disc and the lid, the time that reading takes, music, the drive's registers |
| [flash](flash/README.md) | `Flash` | where the console was sold, its settings, what programs keep in it |

Each folder's README says what it covers, what is missing, where it differs from the console, what its tests check and where its facts come from.

## Put together

```cpp
auto machine = Machine::create(&error);
system::Holly holly(*machine);
system::OnChip chip(*machine);
system::Interrupts interrupts(holly, chip);
system::Flash flash(settings);                                           // or flash.load(image)
system::GdDrive drive(*machine);
system::SoundChipClock clock(*machine);
system::BootRom rom(drive, flash);

machine->devices().add(0x00200000, system::Flash::kBytes, flash, "flash memory");
machine->devices().add(0x005F6800, 0x1500, holly, "Holly");
machine->devices().add(0x005F7000, system::GdDrive::kBytes, drive, "disc drive");       // inside of Holly's range: after it
machine->devices().add(0x00710000, 0xC, clock, "clock");
machine->onchip().add(0xFF000000, 0x01000000, chip, "SH7091");
machine->set_interrupts(&interrupts);
chip.on_cache_control([&](uint32_t ccr) { machine->cache_control(ccr); });
chip.on_queue_target([&](unsigned queue, uint32_t qacr) { machine->set_queue_target(queue, qacr); });
holly.set_channel2(&chip);
holly.set_gd(&drive);                                                    // and set_maple: dreamcast/input

drive.set_disc(disc.get());                                              // dreamcast/loader
rom.install(*machine);                                                   // low memory; the loader's load() writes what comes behind it
machine->start(kProgram);
```

The sound chip gets `set_cd(&drive)`. All of them have events on the machine's clock and go before it does. Where the console was sold is asked in two places, which have to agree: `FlashSettings::region` and the low half of `HollySettings::system_mode`.

Whoever changes the disc calls `GdDrive::open_lid` and `close_lid`; whoever keeps the console's settings between runs saves the flash memory when `Flash::on_change` says so.
