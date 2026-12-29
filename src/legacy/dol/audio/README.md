# dol_audio: the sound of GameCube and Wii

A game of these consoles mixes its sound in two places: in the processor, or in a DSP that runs a program the game brings with it. Finished sound goes out through a DMA; on the
GameCube the disc drive can play a track of its own beside it. This module is the hardware between the game's code and NUE's mixer. The DSP's instructions are not emulated: a
program is recognised by its bytes, and a model written for NUE does its work. The contract is `include/nue_legacy/dol/audio/audio.hpp`.

| Folder | What it does |
|---|---|
| `interface/` | the registers: `dsp_interface.cpp` (0x0C005000) with the mailboxes, the DSP's ROM and its programs (`core`, `loader`, `mailbox`), the audio memory (`aram`) and the DMA of finished sound (`audio_dma`); `audio_interface.cpp` (0x0C006C00) with the sample counter and the disc's sound; `beat`, what keeps both on the ticks of the audio clock |
| `common/` | the audio clock against the time base, the number of a program, and the small programs: the start's stub, the memory card, the Game Boy Advance, and the silent one |
| `output/` | the way to `host_sound`: a voice for the DMA and one for the disc, and the check that the console's clock is a real one |
| `ax/`, `jaudio/` | the models of the two large families of programs, with READMEs of their own |

```cpp
auto sink = dol::make_nue_sink(machine.clock);                          // or any SoundSink
auto dsp  = dol::DspInterface::create(machine, *sink, /*audio_ram=*/true);      // false on the Wii
auto ai   = dol::AudioInterface::create(machine, *dsp, *sink);
dsp->add_programs(dol::common_programs());                              // asked in the order they were added
bus.attach(dol::DspInterface::kBase, dol::DspInterface::kBytes, *dsp);
bus.attach(0x0C006C00, dol::AudioInterface::kBytes, *ai);               // 0x0D006C00 on the Wii
```

Everything runs on the thread of the guest. `gamecube_audio` and `wii_audio` put the parts on their buses.

## The audio clock

Both consoles divide a 54 MHz clock: the Wii by 1125, which gives 48,000 Hz, the GameCube by 1124, which gives 48,043; "32 kHz" is two thirds of either. A frame is 843 ticks of the
GameCube's time base, or 1264.5, and 1265.625 or 1898.4375 on the Wii. The module counts with these fractions, so the counter, the DMA and the disc's sound stay together for ever. A
`SoundSink` gets the consoles' names for the rates, 32000 and 48000; the voices get the true ones.

## A model of a DSP program

A maker looks at the bytes that the game sent and returns a `DspProgram`, or null. The device gives it a `DspPort`:

* `mail()` puts a mail into the box, which holds one. A program on the console waits until the box is empty; here the further mails wait in order, each with its interrupt, which is
  raised when that mail can be read. With an interrupt before its mail the SDK's handler would wait inside the interrupt.
* `mail(value)` of the program gets what the processor sends, at once, unless the DSP is halted: then the mail stays in the box and the game sees it there.
* The SDK lets programs take turns (its music steps aside for a memory card). After a program has said 0xDCD10002 or 0xDCD10003 the device itself carries out 0xCDD10001 (ten mails that
  name the next program) and 0xCDD10002 (back to the ROM). A program that waits is kept as it is, its mailbox is dead, and it hears `resume()` when it goes on.
* A program ends with the next reset of the DSP, or when nobody keeps it. Its destructor takes back its events of the clock.

**A program that nobody knows** says 0xDCD10000 with an interrupt, as all of them do, and nothing more. The log has a line with its length, address, start and hash. The hash is
the one of the emulators' lists, so it says at once which program it is.

## What is implemented

| Part | What works |
|---|---|
| Mailboxes | both, with their bit 15; accesses of 16 and 32 bits (the upper half first), reads of a byte |
| Control register | reset, halt, bit 1, three interrupts with masks, acknowledged by writing a 1; the two busy bits; bit 11, the start without the ROM |
| The DSP's ROM | 0x8071FEED after a reset, the pairs 0x80F3A001 to 0x80F3D001, 0xFEEExxxx for what it does not understand |
| ARAM | 16 MiB, DMA in both directions, 20.5 ticks for 32 bytes, an interrupt for each; empty behind the 16 MiB, which is how `ARInit` measures it. On the Wii the same DMA reaches the second memory |
| Audio DMA | 32 bytes at a time, address and length taken over at the start and at each end of a buffer, blocks left, an interrupt for each buffer and one 17 ticks after the start |
| Audio interface | the counter and its interrupt, rates of the disc's sound and of the DMA, levels |
| The disc's sound | asked for in blocks of 28 frames while its clock runs |
| The start's stub | the mail that `__OSInitAudioSystem` waits for. It is known by the instructions that send it |
| Memory card | the program of the SDK's card library (GameCube, and libogc's for the Wii). The answer is 0: see below |
| Game Boy Advance | the two words for a Game Boy Advance that waits for a program, by FIX94's formula (`common/third_party/fix94`) |

## Accepted, without effect

* The size and the refresh of the ARAM (0x0C005012, 0x0C00501A) are kept and read back. No game changes what the memory is by them.
* The pairs that say where a program goes in the DSP's memories. A DSP address means nothing to a model.
* The memory that a game sets aside for the data of a program that waits stays as it is: a model keeps its data in itself.
* The levels of the audio interface go with the disc's sound only, as on the console.

## Missing

* A program that is in no list is silent. `ax/` and `jaudio/` are the ones that games use; home-made programs (libogc's `asnd`, for example) have no model.
* 0x0C005010 and the other offsets that have no name in any source, and which no library uses. A read gives 0, and the log says it once.
* No console and no game has been tried yet: `dol_bridge` and the ports are to come. What the registers do is known from the sources in
  [THIRD_PARTY_DOL.md](../../../../docs/THIRD_PARTY_DOL.md) and from tests that use them as the SDK does.

## Different from the console, and why

* **The memory card's cipher** lies in the DSP's ROM, which is firmware. The program's answer is 0 instead of an address; the card library reads there and then asks the card whether it is
  open. NUE's cards always are, so nothing is lost with them. A real card on a real slot could not be opened with this.
* **The Game Boy Advance's logo**: speeds below 0 become the direction bit and the speed that GBATEK describes. Dolphin gives them other bits, of which one is the same as speed 4. It is
  the look of the logo during the transfer; the console accepts every value. Which of the two the original program sends was not checked.
* **Work of the DSP takes no time**: a mail is taken as soon as it is sent, and a model answers when it wants to. Models that need time use the clock.
* **ARAM bytes move at the start** of a transfer; the end is told on time. A transfer that is started while another runs waits behind it.
* **The first interrupt of the audio DMA** comes 17 ticks after its start. The moment is Dolphin's: with an earlier one games were seen to fail.
* **The counter at its number**: a number that is written when the counter is exactly there counts for the next time round.
* **Sound that is not in memory** is silent, and said once in the log.
* **A clock that is no clock is not heard.** `make_nue_sink` compares the console's clock with the host's every 50 ms and plays only between half and twice the pace. So a test, or a
  guest with `real_time = false`, never opens a sound device, and the first 50 ms of a console are silent. A slow machine is not muted by this: the guest's clock goes on in real time.

## Tests

`tests/legacy/dol/audio`; none needs a file, a device or a console.

| Test | What it checks |
|---|---|
| `common_clock` | the length of a frame on both consoles, without drift over a day |
| `common_programs` | numbers of programs; what the stub, the memory card's program and the Game Boy Advance's say and write; the key against values of its source |
| `interface_mailbox` | the way from the reset to a program mail by mail, with a program of the test that keeps its code and its mails; interrupts with masks; halt, reset, unknown programs |
| `interface_boot` | the steps of `__OSInitAudioSystem`; a memory card mounted; two programs that take turns |
| `interface_aram` | there and back, the time, `ARInit`'s question, the edges, the Wii |
| `interface_dma` | a ramp arrives whole with left and right in place; ten seconds at four rates with as many interrupts as the clock says and not one frame lost; a change of rate; the edges |
| `interface_streaming` | the counter against the time base over a second and a hundred; the measurement of `AIInit`; the interrupt; the disc's sound |
| `output` | the rates of the voices, the check of the clock, what NUE's mixer plays of both sounds |

**Where they have run**: in the workflow `legacy-ppc` with commit `a7ab4e68`, on Windows x64 all of them; on Linux x64 and ARM64 all but `common_clock`, which did not compile there for want
of an include. The module compiles for Android ARM64, where no tests run. A sound device and a game have not been behind it: what is said of them above is only written.
