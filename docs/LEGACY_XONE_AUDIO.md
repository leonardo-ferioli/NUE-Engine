# legacy_xone_audio: the sound of an Xbox One title

What a recompiled title needs to be heard, over NUE's own audio (`nue_audio`): WASAPI, and the console's audio processor with its XMA decoder. A module of its
own next to `legacy_xone` (`docs/LEGACY_XONE.md`). Option `NUE_WITH_LEGACY_XONE_AUDIO` (needs `NUE_WITH_LEGACY_XONE`), target `nue::legacy_xone_audio`.

```cpp
#include "nue_legacy/xone_audio/audio.hpp"

xone::audio::add_audio();                                           // before load_image
xone::audio::add_audio({.channels = 6, .latency_ms = 20});          // the title mixes 5.1, whatever the device has
xone::audio::add_audio({.silent = true});                           // no device is opened; the title's sound still advances in time
```

The host starts the engine (`nue_init`) as for any program with sound. Without a device, or if it cannot be opened, a clock takes the title's samples at the
right pace, so a title that waits for its sound keeps running.

## Inside

| Folder | What it does |
|---|---|
| `output/` | Where the samples go: a stream of `nue_audio`, the clock, or the one a test gives (`set_output`) |
| `wasapi/` | `mmdevapi.dll`: the enumerator, the device, `IAudioClient2` and its services (render, clock, three volumes), `ActivateAudioInterfaceAsync`, and `Windows.Media.Devices.MediaDevice` |
| `apu/` | The memory that the audio processor sees (`ApuAlloc` and the like) |
| `acp/` | `acphal.dll`: the audio processor |
| `media/` | `mfplat.dll`, `mfreadwrite.dll` |

### WASAPI

Shared mode, render only. A stream keeps the title's buffer in the title's format; the device's callback takes from it without locks, converts to `float`,
applies the volumes and wakes the title's event once per block. There is one endpoint: the system's default device, which NUE follows when it changes.
Buffers of 30 ms and more are exactly as long as asked, as in Windows. The console's enumerator has methods that public headers do not: how many channels the
receiver takes, and a callback for changes. They are known from what titles do with them, and answer with the channels of the mix.

### The audio processor

Titles send it commands and it answers with messages (`acp/hal.cpp`). One thread, `audio processor`, runs the commands in order:

| Command | |
|---|---|
| 1 | Run a flowgraph: a list of 64-bit commands in audio memory, for 128 samples at 48 kHz |
| 2 | Which messages the title wants |
| 7 | An XMA context is filled: start it. An empty one (no input, no ring) is only cleared, and nothing is written to it |
| 16 | The title took blocks from a DMA ring |
| 19 | The title filled one of the two input buffers of an XMA context |

A flowgraph takes samples from XMA contexts through SRC contexts (which change the speed, up to 4 times) into mixing buffers, and writes those to DMA rings that
the title reads. `acp/contexts.hpp` and `acp/flowgraph.hpp` have the layouts. The XMA context is the Xbox 360's, in little-endian, so the decoder is
the one of `legacy_x360` (`XmaUnit`): it works on a copy of the context at the end of the audio memory.

All this comes from what the code of titles writes and reads, so it covers what they use. The differences that are known:

- A flowgraph runs as soon as it arrives, not at the next period of a hardware clock. Titles ask for sound when they need it, and this has less delay.
- The filter that changes the speed is NUE's (32 points, windowed sine), not the console's. At speed 1 the samples are the decoder's, unchanged.
- When the input of a sound ends, the rest is silence and the title gets message 4. A full DMA ring is left alone, with message 8.
- Other commands, and the three kinds of context that no title has asked for yet, only leave a line in the log.

How good the evidence is. There is no console here to compare with, and one title's sound library is behind all of it. High: the code of the title only makes
sense that way. Medium: it fits what the title does, and another reading would too. Low: a choice, where the title shows nothing.

| What | Confidence |
|---|---|
| Arguments of the nine functions, slots of the processor's object, size of the contexts and of a message | high |
| XMA context: the fields that the title writes and reads, the two input buffers, the output ring | high |
| SRC context: the ratio, with 18 bits after the point | high |
| SRC context: the second ratio, taken as the current one | medium |
| DMA context: address, positions, full, last block | high |
| Meaning of the messages, except when a flowgraph is terminated | high |
| Flowgraph commands 1, 2 and 16: contexts and buffers that they name | high |
| Flowgraph command 1: the two counts of uses, which nothing here needs | medium |
| Two pools in the heap, one of them cached; the last argument of `ApuAlloc` | medium |
| A command runs when it arrives and is answered once done; several flowgraphs run in the order they were sent | medium |
| What is heard when a sound has no more input, or the DMA ring is full | medium |
| Codes of errors (no connection, full queue, a second connection, contexts allocated twice), and which reason a terminated flowgraph gives | low |
| The other three kinds of context, and any other command | not known |

### Media Foundation

It starts and stops. `MFCreateSourceReaderFromURL` answers for `http` addresses as a Windows without network does, and files are not read yet
(`MF_E_UNSUPPORTED_BYTESTREAM_TYPE` and a line in the log).

## Not there

Capture, exclusive mode, the communications device, session names and icons, WinMM, XAudio2 (titles bring their own copy, which uses WASAPI).

## Tests

`ctest -R legacy_xone_audio`. No game data: the XMA sounds are made by the test's own encoder.

| Test | |
|---|---|
| `wasapi_windows` | Each script on the module and on the WASAPI of this Windows, comparing every answer. It plays only silence; skipped without a device. `wasapi_windows <script>` runs one |
| `media_windows` | The same for Media Foundation |
| `sound` | The samples: formats, buffers that end in the middle, volumes, pauses, a title and a device at the same time |
| `device` | The device of this machine, with silence: pace, stop, start. Skipped without one |
| `activation` | `ActivateAudioInterfaceAsync` and the console's enumerator |
| `acp` | The audio processor driven like a title's sound library does: sample by sample against the decoder, five speeds, 40 sounds at once, errors |

On ARM64: `python tests/legacy/xone/run_arm64.py --module xone_audio <Windows build> <Android arm64 build>`.
