# The PlayStation voice

The parts that the sound chip of the PlayStation, the two cores of the PlayStation 2 and the PSP's software mixer have in common: a voice that plays ADPCM blocks, its envelope, volumes that sweep, a noise generator, and
the reverb. It knows no registers and no console: the module of each console has the register map, the sound memory, the number of voices and the output.

Module `nue_legacy_spu`, option `NUE_WITH_LEGACY_SPU`, depends on `nue::nue` alone. Tests `nue_test_legacy_spu_*`. All of it is integer arithmetic, and every host gives the same bits.

| Header (`include/nue_legacy/spu/`) | What | Sources |
|---|---|---|
| `voice.hpp` | `RateCounter`: the step rule of every envelope and sweep | `rate.cpp` |
| | `Envelope`, `Volume`, `Noise` | `envelope.cpp`, `volume.cpp`, `noise.cpp` |
| | `interpolate`: the filter between samples, 512 numbers | `gauss.cpp` |
| | `Voice`, over `SoundMemory` | `voice.cpp`, `adpcm.cpp` (the sample decoder) |
| `reverb.hpp` | `Reverb` | `reverb.cpp`, `reverb_filter.cpp` (the way to half the rate and back) |

## How a console uses it

```cpp
const int16_t noise_level = noise.step();                // once per output sample
for (unsigned i = 0; i < 24; ++i) {                      // every voice, whether it is heard or not
    const int16_t before = i ? voices[i - 1].output() : int16_t(0);
    const int32_t out = voices[i].step(memory, bent(i) ? &before : nullptr, noisy(i) ? &noise_level : nullptr);
    left += scale(out, voices[i].left.level());
    right += scale(out, voices[i].right.level());
    voices[i].left.step();                               // step() of the voice does not do this
    voices[i].right.step();
}
```

- **Step everything on every sample.** The chip has one free-running count behind all envelopes and sweeps. Each object here has its own, and they stay together as long as none is skipped: also voices that are off.
- **Make the samples up to a register write before the write.** Several rules are about what was there one sample ago: a fixed volume followed by a sweep within one sample is lost; a loop address that is written
  less than three samples after a key on is overwritten by the first block, if that is a loop start. A module that writes registers first and makes a batch of samples later would run into them where the console does not.
- **Interrupt addresses.** The chip compares them when a voice reads. `SoundMemory` sees `read_block(block)` when the first four samples of a block are read and `read(block + 8)` when the fourth four are, and every
  access of the reverb. As long as a voice stays in a block, the chip goes on matching the first half of it (an interrupt that is enabled again comes again): compare with `voice.address()` for that.
- **A key on** starts the note after four silent samples, as on the chip. `key_on_delay = 0` is for a mixer in software.
- **`ended()`** is true some samples before the end is heard, as the bit of the chip is.
- The mix of the chip: `left` and `right` are sums over all voices, clipped once at the end, and the main volume comes after that. The reverb has its own sum of what is sent to it, with a clip of its own.

## What it covers

| Part | State |
|---|---|
| ADPCM blocks: 5 filters, shifts 0 to 12 | implemented, with the chip's rounding |
| filters 5 to 15, shifts 13 to 15 | implemented: they act as filter 0, and as -0x80 or 0 |
| flags: end, repeat, loop start | implemented. The other five bits do nothing, as on the chip |
| a voice that enters a block in the middle (addresses with bit 3) | implemented |
| reading ahead by 4 to 8 samples, one halfword of a block at a time | implemented |
| pitch to 0x3FFF (`max_pitch`), pitch modulation with the chip's sign error from 0x8000 on | implemented |
| interpolation over four samples | implemented |
| envelope: both curves, both directions of the sustain, levels that the program writes, negative levels | implemented |
| volumes: fixed, sweeps in all eight modes | implemented |
| noise: 16 shifts, 4 steps | implemented |
| reverb: 32 registers, wrap of the work area, order of the accesses, the errors at volume -0x8000, resampling with 39 numbers | implemented |
| the PSP's own envelope curves, its linear resampling and its other kinds of voice | not here: they are not this chip's, and belong to `src/legacy/psp/audio` |

Nothing is accepted and ignored, and no function stands in for something that is not written.

## Where it differs from the console

- **The header of a block is read once**, with its first samples. The chip reads it again on every output sample, so a program can change the flags of a block while it plays. The data is taken with the header as well,
  up to 24 samples (of the sound) before the chip would take the last of it.
- A voice that enters a block in the middle calls `read_block` for all of it, so the first half is seen as read too. The chip reads its header a sample later than the rest.
- Within one output sample the order is fixed: read, move, interpolate, envelope. The chip takes the registers of one voice after the other during the sample; what a write in the middle of a sample does is the
  owner's business.
- The chip looks at key on and key off every second sample, and drops them in a voice that was just keyed on. The owner of the registers has that grid; `key_on()` is the moment at which the chip acts.
- **Not known**: whether the PlayStation 2 wraps a reverb address at its programmable end in the way the PlayStation does at the end of its memory; whether its voices wait the same four samples after a key on
  (`key_on_delay`); all measurements are of the PlayStation. Which side of the reverb works on even samples depends on the moment the console was switched on; here the left side does.

## Tests

| Test | What it checks | Where its truth comes from |
|---|---|---|
| `envelope` | the length of attack, decay and release for each shift; every curve and direction on every sample; the fall past zero, the knee at 0x6000, the slowest rates, the rate that never steps; the shared count; written levels | formulas (steps to go, times samples per step); the rule written a second time in another form (`spu_rate_rule.hpp`); sequences worked out by hand |
| `volume` | eight modes of sweep with every rate from eleven levels; where an inverted exponential fall stops; what happens to a fixed level that a sweep overtakes | the same second rule; ten levels read on consoles (psx-spx) |
| `noise` | the first values, all 65535 of them once each, the samples in which it moves for every setting | by hand; the period of the shift register; the places of the clock as measured |
| `adpcm` | shifts, filters, rounding, clipping | by hand; NUE's own decoder, which must agree exactly with one filter product and within one unit with two |
| `interpolate` | shape, sum and smoothness of the 512 numbers, the cuts of the four products | properties of the table that do not depend on it: 255/256 for every four, one bell, no number out of line |
| `voice` | the period of a tone at four pitches; loops, ends, flags, written loop addresses; the sample in which each part of a block is read; the four silent samples; modulation, noise; reading while off | a sine that the test encodes; the formula of the reading moments, with the example that was measured; pitches worked out by hand |
| `reverb` | echoes at the distance of the registers; a room with all registers against the formula written a second time; one turn on paper; order and wrap of the addresses; silence; the switch for writing | the delay as a sum of registers and filter lengths; `spu_room.hpp`; by hand; the order and the wrap as measured |
| `same_bits` | a scene with everything at once gives one number on every host | a port of the rules to Python, whose integers have no size and whose shifts round down |

No test has a recording of a console in it: there is none under a licence that allows it. Where a rule was measured, the test says so and has the number.

## Origin

| What | From | Licence | Where |
|---|---|---|---|
| the 512 numbers of the interpolation | [RecompOne](https://github.com/BlackLabelHQ/RecompOne) `23ba391b3535eb8f0890640d411e3217384e3475`, `RecompOne.Runtime/Hardware/Spu.cs` | MIT, (c) 2026 flaffy (`licenses/BlackLabelHQ__RecompOne.txt`) | the table in `gauss.cpp` |
| the 20 numbers of the reverb's filters | [ares](https://github.com/ares-emulator/ares) `620acad1fa87ad7e04abc1994621e21932693064`, `ares/ps1/spu/spu.hpp` | ISC, (c) 2004-2025 ares team, Near et al (`licenses/ares-emulator__ares.txt`) | the table in `reverb_filter.cpp` |
| the rules, all of them | [psx-spx](https://github.com/psx-spx/psx-spx.github.io) `581b3f9bc5342d0a76a5a425891c30084f139738` (branch `master`), `docs/ps1/spu/soundprocessingunitspu.md` | none stated: facts, no text and no table copied | everywhere |

The rest is written here. That edition of psx-spx is newer than the one the other PlayStation parts use (`6d7d1bc1`), and has measurements of the sound chip on several consoles that change older rules: the rounding
of the decoder, the shared count, the level past zero, the moments of the reads, the four silent samples, the precision of the reverb.

For the register of licences: both tables are numbers that are in the chip and the same in every implementation; they are taken from permissive sources with their notices. The reverb in RecompOne's `Spu.cs` says of
itself that it was copied from DuckStation; nothing of it is here.

NUE's own decoder (`nue_adpcm_psx_decode_frame`) is made for streams in files and is not used here: it rounds in another order, turns blocks with the flags 7 and above into silence, and treats shifts above 12 as 9.
The chip does none of the three.
