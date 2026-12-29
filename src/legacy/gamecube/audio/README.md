# gamecube_audio: the sound of the GameCube

This console's part of [dol_audio](../../dol/audio/README.md): the devices on its bus, 16 MiB of audio memory, the programs its games use, and the sound that comes from the disc. The
contract is `include/nue_legacy/gamecube/audio/audio.hpp`.

```cpp
gamecube::AudioDesc desc;
desc.stream = [&](std::span<uint8_t> block) { return disc->stream(block); };    // 32 bytes of the running track; false: none runs
auto audio = gamecube::Audio::create(*guest, desc);                             // it stays until the guest runs no more
```

| File | What it does |
|---|---|
| `audio.cpp` | makes the DSP's registers (0x0C005000) and those of the audio interface (0x0C006C00), puts them on the bus, and gives the DSP its programs: the small ones, AX, JAudio, in this order |
| `stream.hpp` | from the disc interface, which gives a track as it lies on the disc, to the audio interface, which wants sound |
| `decode_dtk.cpp` | the decoder of a track |

## Implemented

* Everything that `dol_audio` has, with the GameCube's clocks: 48,043 and 32,028 Hz.
* **Tracks of the disc** (DTK): blocks of 32 bytes with 28 frames in CD-XA's ADPCM, four filters, the history unrounded in 1/64 of a step. The drive's sound has its own voice in NUE's
  mixer, with the levels of the audio interface and at the rate that the game sets. A block is asked for when the console has played the one before, so where the drive says it is
  (`DiscInterface`) and what is heard agree.
* `AudioDesc::sink` for ports and tests that want the sound themselves; without it the sound goes to NUE's mixer.

## Accepted, without effect

See `dol_audio`.

## Missing

* The models of AX and of JAudio are packages of their own (`dol/audio/ax`, `dol/audio/jaudio`). A game whose program has no model yet is silent but for the tracks of the disc and what
  its processor mixes; the log names the program.
* It has not run with a game: the bridge, the disc interface and the ports are to come.

## Different from the console, and why

* The history of the ADPCM starts from zero whenever the disc says that nothing plays. If a track follows another without a gap, it goes on with the history of the first. The first block of
  a track says how it wants to be decoded and usually asks for no history, so nothing is heard of this.
* Bits 6 and 7 of a block's header are left out. The standard has four filters, and no more are known.
* The second copy of the two headers is not compared with the first: files have no reading errors.

## Tests

`tests/legacy/gamecube/audio`; none needs a file, a device or a console.

| Test | What it checks |
|---|---|
| `dtk` | samples worked out by hand for each filter; sound that hits the ends of the range and comes back; a tone through an encoder of the test, with each filter alone and with the best of them: more than 40 dB, and the history of both sides equal bit by bit |
| `audio` | the devices at their addresses on a bus of the test; the rate of the DMA set in one and heard in the other; a program that is found and runs; a track from the encoder to the sink, its end, and the same track again; NUE's mixer as the sink |

**Where they have run**: all of them in the workflow `legacy-ppc`, run 52447240093 with commit `9bb01b44`, on Linux x64, Linux ARM64 and Windows x64. The module compiles for Android ARM64,
where no tests run. The bridge, the disc interface and a game have not been behind it: what is said of them above is only written.
