# Third-party code used by the audio module

Vendored code lives in `src/audio/third_party/<name>/` with the upstream licence file next to it and an `UPSTREAM.txt` (source, commit, what was copied). It
is compiled into `nue_audio` through the `nue_fragment.cmake` of each folder and sits behind our own interfaces (`audio_codec.h`, `audio_dsp.h`), so each piece
can be replaced. Downloaded code was reviewed statically (no process / network calls beyond what a codec needs) and executed only by building and testing it.
Date of every copy: 2026-10-25. **The user reviews the licences afterwards.**

| Folder | Upstream | Pinned commit | Licence | Original path(s) | Changes | Used where |
|---|---|---|---|---|---|---|
| `stb_vorbis/` | https://github.com/nothings/stb | `003501f6d7a8668ce8b6d875e34dd97ad0d5d5b5` | MIT **or** public domain (Unlicense), `LICENSE` | `stb_vorbis.c` v1.22 | none; built with `STB_VORBIS_NO_STDIO`, `STB_VORBIS_NO_PUSHDATA_API` | `codecs/dec_vorbis.cpp` |
| `dr_flac/` | https://github.com/mackron/dr_libs | `ea33eedde32b3a1baa92bb78fc98c4711f890623` | Unlicense **or** MIT-0, `LICENSE` | `dr_flac.h` v0.13.4 | none; `dr_flac_impl.c` (3 lines, ours) defines the implementation without stdio / Ogg | `codecs/dec_flac.cpp` |
| `opus/` | https://github.com/xiph/opus tag v1.6.1 | `22244de5a79bd1d6d623c32e72bf1954b56235be` | BSD-3-Clause, `COPYING`; royalty-free patent grant | `include/`, `celt/`, `silk/`, `silk/float/`, `src/` (sources listed by upstream `opus_sources.mk`, `celt_sources.mk`, `silk_sources.mk`, float build), `COPYING`, `AUTHORS` | none to the files; `config.h` and `nue_fragment.cmake` are ours; no SIMD, no `dnn/` | `codecs/dec_opus.cpp` (decoder); the encoder is compiled in for tier 3 |
| `ebur128/` | https://github.com/jiixyj/libebur128 | `67b33abe1558160ed76ada1322329b0e9e058b02` | MIT (`COPYING`, (c) 2011 Jan Kokemuller); `queue/sys/queue.h` BSD-3-Clause (Regents of the University of California) | `ebur128/ebur128.c`, `ebur128.h`, `ebur128/queue/sys/queue.h` | none; built with `_USE_MATH_DEFINES` and `M_PI` defined (strict C99 hides it) | `dsp/loudness.cpp` |
| `signalsmith/` | https://github.com/Signalsmith-Audio/signalsmith-stretch and https://github.com/Signalsmith-Audio/linear | stretch `88061fd4eda56a2353c5d65c74aa3f4ccf76f9da`, linear `7bb1c8f36794d6980080ce817c91f8da8fe56a66` | MIT (`LICENSE-stretch.txt`, `LICENSE-linear.txt`) | `signalsmith-stretch.h` v1.3.2; `stft.h`, `fft.h`, `linear.h`, `approx.h` | none (header only; platform FFT backends not copied) | `fx/stretch.cpp` |
| `lc3/` | https://github.com/google/liblc3 | `f9c127fd35975a0494b9e187589501ee984dc4b6` | Apache-2.0 (`LICENSE`) | `include/lc3.h`, `include/lc3_private.h`, `src/*.c|h` | none | `codecs/lc3.cpp` |
| `minimp3/` | https://github.com/lieff/minimp3 | `eeac2cfdd459f29581132419f870c55cb76c1ddc` | CC0 1.0 (`LICENSE`) | `minimp3.h`, `minimp3_ex.h` | none; `minimp3_impl.c` (ours) defines the implementation, float output | `codecs/dec_mp3.cpp` |
| `mysofa/` | https://github.com/hoene/libmysofa | `648eed03472e6720a1ea45d1a1f86c4efb569ff9` | BSD-3-Clause style (`LICENSE`) | `src/hdf/*`, `src/hrtf/{reader,check,spherical,tools}.c`, `mysofa.h`, `portable_endian.h` | none; `config.h` and `mysofa_export.h` (ours) | `spatial/sofa.cpp` |
| `zlib/` | https://github.com/madler/zlib tag v1.3.1 | `51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf` | zlib licence (`LICENSE`) | inflate only: `adler32.c crc32.c inffast.c inflate.c inftrees.c zutil.c` + headers | none; built with `Z_PREFIX` (symbols are `z_` prefixed) | libmysofa (`gunzip.c`) |
| `vgmstream_notice/` | https://github.com/vgmstream/vgmstream | `d9875b1fff307e4759dfb85e49e3d5e6fb196f7c` | ISC-style, `COPYING` (lists portions by other authors in files not used) | `src/coding/{psx,ngc_dsp,ea_xa,ea_xas,ima}_decoder.c` read, **not copied** | - | `codecs/adpcm.cpp` is written against their behaviour; licence shipped as a precaution |

## Data tables typed in by hand

* `dsp/i3dl2.cpp`: the 30 I3DL2 environment presets (IA-SIG I3DL2 Level 2 guideline table, as exposed by DirectSound `DSFX_I3DL2_ENVIRONMENT_PRESET_*`).
  Cross-checked number by number against `dsound.h` of Wine as mirrored in mingw-w64 (commit `7ce22f6637cc93fd2eb37c8a645908c92bb80bbd`, **LGPL-2.1**).
  Nothing was copied from that file (no code, no comments, own struct layout), but the numbers are identical by nature. **Flagged for the user.**

## Test data with an UNCONFIRMED licence (experiment)

* **`tests/audio/data/MIT_KEMAR_normal_pinna.sofa`** (1.1 MB, copied unchanged from libmysofa `share/`, commit `648eed03`): the MIT KEMAR dummy-head HRTF (Gardner & Martin, MIT Media
  Lab, 1994) converted to SOFA. The converted file says "No license provided, ask the author for permission"; the original MIT data came with a permission to use, copy or modify
  "with or without fee". **Added at the project owner's request as an experiment; the licence is not confirmed.** It is used only by `tests/audio/test_spatial.cpp`, is not linked
  into the library and is not installed (`tests/audio/data/NOTICE.txt` says the same). Before a release that ships the repository's data, either confirm the licence with the MIT
  Media Lab / the converter or delete the file and point the test at a database with a clear licence through `NUE_TEST_SOFA` (CIPIC subject 003: UC Regents licence, any use if
  the notice is kept, was also checked locally: 1250 directions, 200 taps).
* **No HRTF data ships with the engine library itself**: the loader reads whatever file the application gives it.

## Consulted, not copied

| Project | Licence | Why it matters |
|---|---|---|
| libsamplerate (libsndfile), speexdsp resampler | BSD-2-Clause / BSD-3-Clause | design reference for the polyphase kernel |
| OpenAL Soft (reverb model code) | LGPL-2 | reference for the EFX / EAX reverb model; no code copied (only the preset numbers below) |
| libspatialaudio | LGPL-2.1+ (or commercial) | reference for ambisonic / binaural layout; **not used because LGPL** |
| FFmpeg n7.1 `wmaprodec.c`, `wmaprodata.h` | LGPL-2.1+ | read to learn the WMA Pro / XMA bitstream; the decoder `codecs/xma.cpp` is written from scratch, no code copied (only the number tables below). Official ffmpeg 9.1 build used outside the repository to compare the output |
| FFmpeg n7.1 `wmadec.c`, `wma.c`, `wmadata.h`, `aactab.c`, `wma_freqs.c` | LGPL-2.1+ | read to learn the WMA 1 / 2 bitstream; `codecs/wma.cpp` is written from scratch, no code copied (only the number tables below). Same comparison with the ffmpeg 9.1 build |
| vgmstream `xwb.c`, Microsoft's XMA2 format structures | ISC-style / - | field layout of XMA headers in WAV files |
| Wine / mingw-w64 `dsound.h` | LGPL-2.1 | see the I3DL2 table above |

## Data copied with an UNCLEAR / LGPL-tree licence (flagged, the user resolves it)

**Weighs more since 2026-12-26.** NUE is now AGPL-3.0-only or commercial (`LICENSING.md`). Under the AGPL these tables are no problem. The
commercial licence covers only what the copyright holder owns or holds under a permissive licence, so before the first commercial licence is
signed each item below has to be settled: facts that carry no copyright, replaced, or left out of that build.

* **`src/audio/dsp/efx_presets.inc`**: the 113 reverb environment presets (EAX 1.0 / 2.0 environments, I3DL2 and game presets in EFX units), generated by a script from OpenAL Soft
  `include/AL/efx-presets.h` at commit `bb3387b0fc5d3071a30c6d003b415dc6e77f3d62` (https://github.com/kcat/openal-soft). The file has no licence header of its own (GitHub reports
  NOASSERTION); it lives in the OpenAL Soft tree (LGPL-2) and its numbers are the converted EAX presets of Creative's EFX utilities. Used by `dsp/efx_presets.cpp`. Added at the
  project owner's request ("licence problems are mine to solve"); to remove it, delete the two files and the `nue_efx_preset*` API.

* **`src/audio/codecs/xma_tables.inc`**: the number tables of the XMA / WMA Pro bitstream (Huffman code lengths and symbols, run / level pairs, band edges), generated by a script
  from the numbers in FFmpeg `libavcodec/wmaprodata.h`, tag `n7.1` (https://github.com/FFmpeg/FFmpeg, **LGPL-2.1-or-later**). They are facts of Microsoft's format: any decoder needs
  exactly these numbers. No code, names or comments come from there. Used by `codecs/xma.cpp` and by the test encoder `tests/audio/xma_writer.hpp`. **They end up inside
  `nue_audio`, so in every game that links it.** The project owner chose this (2026-12-24: own code plus the tables). To remove them, delete the file, `codecs/xma.cpp`,
  `codecs/dec_xma.cpp` and `nue_legacy_x360_xma`.

* **`src/audio/codecs/wma_tables.inc`**: the number tables of the WMA 1 / WMA 2 bitstream (Huffman code lengths and symbols, run / level pairs, band widths, line spectral codebook),
  generated by a script from the numbers in FFmpeg `libavcodec/wmadata.h`, `aactab.c` and `wma_freqs.c`, tag `n7.1`, **LGPL-2.1-or-later**. Same case and same decision as the XMA tables:
  own code plus the tables. Used by `codecs/wma.cpp` and by the test encoder `tests/audio/wma_writer.hpp`. **They end up inside `nue_audio`, so in every game that links it.** To
  remove them, delete the file, `codecs/wma.cpp`, `codecs/dec_wma.cpp` and the `open_wma` line in `codecs/adec.cpp`.

## Licence summary for the user

* Permissive (MIT, Unlicense / MIT-0, BSD-3, ISC): everything vendored. Keep the notices (they are in the folders).
* **LGPL / GPL: no code is linked or copied.** libspatialaudio and Wine's `dsound.h` were read for ideas and numbers only (the I3DL2 table is cross-checked, not copied).
  **Exception (data, flagged above):** the EFX / EAX preset numbers come from OpenAL Soft's `efx-presets.h` (LGPL tree, no header of its own), the XMA and WMA tables from FFmpeg's
  `wmaprodata.h`, `wmadata.h`, `aactab.c` and `wma_freqs.c` (LGPL-2.1+), and the MIT KEMAR test file has no licence.
* **Unclear**: none of the vendored files. vgmstream's `COPYING` lists "portions" by other authors; none of those files were used.
* Patents: XMA and WMA are Microsoft formats; nobody here has checked patents on them. Opus has a royalty-free grant; AOM's IAMF (not started) comes with the AOM patent licence which must be read before shipping it.
