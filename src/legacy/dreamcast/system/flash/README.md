# The flash memory

`system::Flash` ([flash.hpp](../../../../../include/nue_legacy/dreamcast/system/flash.hpp)): the 128 KiB at 0x00200000 where the console keeps where it was sold, its number, the settings that people made, and what programs put there. It is made new from `FlashSettings`, or
loaded from an image. Programs reach it through the boot ROM ([../bootrom](../bootrom/README.md)); as a `machine::Device` it is the chip itself.

| File | What is in it |
|---|---|
| `flash.cpp` | the five partitions, the factory's text, the settings, images, reading, writing and erasing as the boot ROM offers them |
| `blocks.cpp` | the partitions that are made of blocks: head, map, check values, the last block with a number, making room |
| `chip.cpp` | the commands that a program writes to the chip |
| `crc16.hpp` | the check value of a block, which is also the one of a disc's Q channel |

## What it covers

| | |
|---|---|
| **Implemented** | |
| partitions | 0 factory (0x1A000, 8 KiB), 1 reserved (0x18000, 8 KiB, zeros), 2 settings (0x1C000, 16 KiB), 3 what programs keep (0x10000, 32 KiB), 4 (0x00000, 64 KiB). 2 to 4 are made of blocks |
| the factory's text | `00000`, `00110`, `00211` and so on: the third digit is the region, the fourth the language it was sold with, the fifth the television; then the console's name; the same again 0xA0 further. The console's number at 0x1A056 |
| settings | block 5 of partition 2: seconds since 1950, language, mono, whether a disc starts by itself. A program that changes them there and `Flash::settings` see the same |
| blocks | 64 bytes: number, 60 bytes, CRC-16 (0x1021 from 0xFFFF, turned over); a map at the end of the partition; the last one with a number counts, and one with a wrong check value does not |
| writing | turns ones into zeros and never back; `erase` turns a whole partition into ones. `on_change` is called after each operation that changed something, so that a program can keep the image |
| images | exactly 128 KiB, with five digits where the factory's text is. A partition without its head is made new, with a line in the log |
| the chip | programming a byte (AA, 55, A0), erasing a partition (AA, 55, 80, AA, 55, 30) or all but the factory's (10 instead of 30), who made it (90), back to reading (F0) |
| **Missing** | |
| time | programming and erasing take none. A program that waits for the byte to be there sees it at the first look; one that measures how long the chip takes would find it too fast |
| suspending an erase, protecting a sector | commands of the chip that no program is known to use. The log says once that a write was no command |

## Where it differs from the console, and why

- **The number of a new console is made up**: `4E 55 45 00 00 00 00 01`. A port can give each installation its own (`FlashSettings::console_id`).
- **The factory's partition cannot be written by a program**, neither through the boot ROM nor through the chip. flycast protects it in the chip, too; that the ROM says so (-1) is concluded from that.
- **`set_settings` makes room by itself** when the partition is full: it puts back the last block of each number. On the console the menu does that.

## Tests

| Test | What it checks | Where its truth comes from |
|---|---|---|
| `flash` | the text of three regions; settings where a program looks for them, found by a second reader in the test; blocks written until the partition is full, the last of each number, making room; damaged blocks and places; writing and erasing; images, whole, cut, wrong and damaged; the chip's commands | offsets and forms are KallistiOS'. The CRC is checked with the published values of CRC-16/GENIBUS and CRC-16/GSM for "123456789" |

## Origin

Nothing was brought. Facts and behaviour were read in:

| Source | Licence | What was learned |
|---|---|---|
| [KallistiOS](https://github.com/KallistiOS/KallistiOS) `2c959905c17a4185189a65256724426d09e07b33`, `hardware/flashrom.c`, `dc/flashrom.h` | the project's own, a BSD text of three clauses | partitions, blocks, map, the settings block |
| [Deecy](https://github.com/Senryoku/Deecy) `13f9a947ab7a8b4ec4b1df0c856950e436a7cc11`, `flash.zig` | MIT | the order of the chip's commands |
| [flycast](https://github.com/flyinghead/flycast) `b515623`, `core/hw/flashrom` | GPL-2.0: behaviour only, no line of it | what is protected, which sectors the chip has, the heads that a damaged image needs |
