# Third-party code in the ATRAC decoders (`src/legacy/atrac`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md).

## Brought in

Nothing.

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| FFmpeg (`libavcodec/atrac3plus.c`, `atrac3plusdec.c`, `atrac3plusdsp.c`, `atrac3plus_data.h`, `atrac3.c`, `atrac3data.h`, `atrac.c`), commit `17390c2aafca07f5706fd072cc947e185706e8ee` | LGPL-2.1-or-later | the only open description of both bitstreams. The decoders are written from scratch in a structure of their own: no code, names or comments come from there, only the number tables below |
| RPCS3 (`cellAtrac`, `cellAdec`), commit `87c3b58b0e41e6a70dccdecb1c4ce610c0975156` | GPL-2.0 | the two bytes that describe a stream, and which frames a game hands over |
| PPSSPP (`Core/Util/AtracTrack.cpp`), commit `29f0a23d470b160606fe0c25f0f663baa3b8d226` | GPL-2.0-or-later | the fields of an `.at3` header, and how many samples each codec is late by. Its `ext/at3_standalone` is a copy of FFmpeg's decoders and says nothing more |
| MultimediaWiki, page ATRAC3plus | not checked: only read | names of the parts of a frame |

## Data tables

The numbers a decoder shares with every other one because the format fixes them: code tables, scale factors, windows, filter coefficients. Each row says where the
numbers were read and what they are, as [THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md) does for WMA and XMA. All were read in FFmpeg `libavcodec/` at the commit above
(https://github.com/FFmpeg/FFmpeg, **LGPL-2.1-or-later**). A script wrote the `.inc` files; it is not in the tree. They end up inside `nue_legacy_atrac`, so in everything that
links it.

| Table | In the tree (`src/legacy/atrac`) | Read in | Why it is a fact of the format |
|---|---|---|---|
| Prefix codes of word lengths, code tables, scale factors, gain control and tones | `atrac3plus/side_codes.inc` | `atrac3plus_data.h` | the codewords of the bitstream; kept as the number of codewords of each length and the symbols in order |
| 87 prefix codes of the spectrum, and the 112 ways to use them | `atrac3plus/spectrum_codes.inc` | `atrac3plus_data.h` | the same |
| Shapes and weights that word lengths and scale factors are told against, the short lists of code tables, 1024 numbers of noise | `atrac3plus/shapes.inc` | `atrac3plus_data.h`, `atrac3plusdsp.c` | a frame says only which one it means; the noise is what the format's decoder adds, number by number |
| 384 taps of the 16-band filter | `atrac3plus/prototype.inc` | `atrac3plusdsp.c` | the encoder splits the sound with the same filter. Unfolded and without the signs of the modulation: half of a symmetrical low-pass |
| Loudness of the 15 noise levels; three mantissas of the scale factors; seven steps of the word lengths | constants in `atrac3plus/dequantise.cpp` and `tables.cpp` | `atrac3plusdsp.c` | the scale of the lines; FFmpeg has them as lists of 64 and 8 numbers, here they are computed |
| Edges of the 32 zones of both codecs, which bands share a noise level, the four matrices of joint stereo | constants in `atrac3plus/block.hpp`, `atrac3/sound_unit.cpp` and `atrac3/joint_stereo.cpp` | `atrac3plusdsp.c`, `atrac3data.h` | the layout of the spectrum and of the pair |
| Seven prefix codes of the spectrum of ATRAC3, 48 taps of its band splitter | `atrac3/tables.inc` | `atrac3data.h`, `atrac.c` | as above |

`tests/legacy/atrac` uses the same `.inc` files for the frames it writes. `tests/legacy/atrac/recorded_plus.inc` and `recorded_three.inc` are frames made of random choices and the
sound that a model of FFmpeg's decoder gives for them. The model was written step by step after FFmpeg, in Python, only to compute these numbers, and is not in the tree: nothing of
FFmpeg's text is in them, and no sound of anybody.

## For the owner

- The code is our own; the number tables were read in an LGPL project. Whether they may be used under the commercial licence is the same question as with WMA and XMA
  ("Data copied with an UNCLEAR / LGPL-tree licence" in [THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md)). Under the AGPL they are no problem. To remove them, delete `src/legacy/atrac`
  and its tests: nothing works without them.
- ATRAC is a name of Sony's. Whether patents on ATRAC3 or ATRAC3plus are still in force was not looked into.
