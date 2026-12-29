# atrac: ATRAC3plus and ATRAC3

Decoders of the sound codecs of PlayStation 3 and PSP, written for NUE from the bitstream up. The module knows no console and needs nothing but the C++ library; the layers of both
consoles call it, and `nue::audio` can later. The contract is `include/nue_legacy/atrac/atrac.hpp`. It is off by default (`NUE_WITH_LEGACY_ATRAC`).

```cpp
atrac::File file;
if (!atrac::parse_at3(bytes, file, &error)) return refuse(error);               // the beginning of the file is enough
auto decoder = atrac::Decoder::create(file.stream, &error);
std::vector<float> samples(atrac::frame_samples(file.stream.codec) * file.stream.channels);
decoder->decode(frame, samples);                                                // file.stream.frame_bytes from file.data on; drop the first file.delay samples
```

**No real file has been decoded.** The project has none, so everything below was checked with frames that its own tests made: see "Tests".

## Files

| File | What it does |
|---|---|
| `decoder.cpp` | chooses the decoder |
| `riff.cpp`, `parameters.cpp` | headers of `.at3` files; the two bytes that describe a stream elsewhere |
| `common/` | what both codecs share: bits, prefix codes, the cosine transform, gain control |
| `atrac3plus/frame.cpp` | a frame is a row of blocks, one for each channel or pair; where each channel comes out |
| `atrac3plus/block.cpp`, `word_lengths.cpp`, `scale_factors.cpp`, `spectrum.cpp`, `gain_data.cpp`, `tones.cpp` | read a block, part by part, in the order of the bitstream. Nothing is computed there |
| `atrac3plus/dequantise.cpp`, `tone_synthesis.cpp`, `filter_bank.cpp`, `synthesis.cpp` | make its sound: lines with scale, noise and the exchange between a pair; the transform of each band, gain control, sines; the filter that joins 16 bands |
| `atrac3/frame.cpp`, `sound_unit.cpp`, `joint_stereo.cpp`, `band_joiner.cpp` | the same for ATRAC3: 4 bands, peaks instead of sines, joint stereo |
| `*.inc` | the numbers of the format, written by a script: see [THIRD_PARTY_ATRAC.md](../../../docs/THIRD_PARTY_ATRAC.md) |

## Implemented

* **ATRAC3plus**: 1, 2, 3, 4, 6, 7 and 8 channels, frames of 2048 samples. Every mode of word lengths, scale factors, code tables, gain control and sines, all 112 code books, noise, both
  window shapes, bands that a pair shares, exchanges or turns upside down.
* **ATRAC3**: 1 and 2 channels, frames of 1024 samples. All selectors with codes of both kinds, peaks, gain control, joint stereo with its matrices and weights.
* **`.at3` files** of both kinds with `fact` and `smpl`; the data chunk may go on beyond what is there. Loops count from the first sample of the sound, after `delay`.
* **Damage**: a frame is read whole before any of it is computed. If something in it cannot be, or it ends too early, `decode` answers false and gives silence, and what waited for the
  next frame is dropped: the next one begins as after `reset`. In joint stereo the mix that the last whole frame told goes on.

## Read over, without effect

* A block of the third kind after the channels of a frame ("extension"), and all that follows it.
* The level and table for noise over the whole spectrum that a block of ATRAC3plus may end with. What the codec does with them is written nowhere.

## Missing

* **Sines whose amplitudes are told for a band and not for each one** (ATRAC3plus). How such a frame goes on is not known: FFmpeg refuses them too. The frame counts as damaged.
* Files of other kinds: `.oma` and `.aa3` with their EA3 header, and encrypted ones. Frames taken out of PAMF, PSMF or AVI files work with a `Stream` that the caller fills in.
* ATRAC3 with more than two channels, which files put side by side as pairs: a decoder for each pair does it. ATRAC1, ATRAC Advanced Lossless and ATRAC9 are other codecs.
* There is no encoder; `cellAtrac` and the PSP's library have none for games either.

## Different from other decoders, and why

What the consoles' own decoders do in these places is not known; FFmpeg is what there is to compare with.

* The window flags of bands that a block does not reach count as "sine". FFmpeg keeps those of the last frame that had them; it matters for one frame when a stream widens.
* FFmpeg's sound is not limited, and neither is this one: 1.0 is full scale, and what goes beyond it is the caller's to cut.
* FFmpeg goes on after a damaged frame with what waited from the one before.

## Tests

`tests/legacy/atrac`. None needs a file, a device or a console. `bit_writer.hpp` and the `*_writer.hpp` write frames in any coding mode; `plus_encoder.hpp` and `three_encoder.hpp` are
small encoders that work by the definitions of the transforms, with a sum for every number, so that they share nothing with the fast ways of the decoders.

| Test | What it checks |
|---|---|
| `prefix_codes` | every codeword of every code, and that no sequence of bits is without a meaning |
| `plus_side`, `plus_spectrum`, `plus_gain_tones` | every coding mode of ATRAC3plus with random values, written and read back; every symbol of the 112 code books; values that no frame may have |
| `three_units` | the same for ATRAC3: every selector with both kinds of codes, peaks, gain points |
| `transforms` | the cosine transform against its definition; each filter bank with its analysis: windows in all pairs, gain control, 16 bands, 4 bands |
| `plus_decoder`, `three_decoder` | silence, tones, noise and an attack with gain control through encoder and decoder; which channel comes out where; exchanged, negated and repeated lines; every matrix and weight of joint stereo |
| `plus_tones` | frequency, loudness and phase of the sines, and the moments they set in and end, to the sample |
| `damage` | frames cut at every length, with changed bits, and of nothing but chance; jumps; blocks out of place |
| `recorded` | 76 frames of ATRAC3plus and 21 of ATRAC3 that between them have every mode, against the sound that a model of FFmpeg's decoder gives for them: level, peak and samples of each |
| `riff` | headers of both kinds, cut at every length, with loops, and of other formats; the two bytes |
| `against_ffmpeg` | the recorded frames as files through the program `ffmpeg`, all samples compared. Skipped where the program is not installed |

What this does not say: whether a frame that Sony's encoder made sounds right. A mistake that FFmpeg makes too would not be found, and no other decoder has been compared.

**Where they have run**: all but `against_ffmpeg` in the workflow `legacy-ppc`, run 52451265080 with commit `20e00b3f`, on Linux x64, Linux ARM64 and Windows x64. `against_ffmpeg` was
skipped there, because the runners have no `ffmpeg`: it is compiled, and has never compared anything. The module compiles for Android ARM64, where no tests run. No layer of a console and
no game has been behind it.
