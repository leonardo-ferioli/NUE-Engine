# host_sound: from a console's sound to NUE's mixer

The sound of every console of this family ends here. The console's side (`dol_audio`, `ps3_audio`, `wiiu_audio`) decodes and mixes as the console did; this module takes the
finished frames to `nue_audio` and settles the one thing neither side can: the console's clock and the device's never agree. The contract is `include/nue_legacy/host_sound/output.hpp`.

| Who leads | Class | For |
|---|---|---|
| the device | `Pull`: asks for blocks when they are needed | PlayStation 3: `cellAudio` waits for its blocks, so the console's pace is the device's |
| the console | `Push`: takes what is made when it is made | GameCube and Wii (audio DMA), Wii U (AX every 3 ms) |
| nobody | `Ticker`: calls at a fixed time without drift | whatever of a console has to go on by itself |

## What is here

| Folder | What it does |
|---|---|
| `stage/` | the mixer that the voices of the process share, the device behind it or the clock in its place, and the voice itself |
| `layout/` | from the console's channels to the mixer's, with the levels of both sides |
| `resample/` | the curve between the samples: sinc under Kaiser's window, 32 samples and more |
| `pull/` | blocks of the console's size, whatever the device asks for |
| `push/` | the ring, its length, the controller that keeps it there, levels, and what takes the clicks out |
| `ticker/` | absolute times on a thread, with a wait of its own for Windows and for the others |

### The mixer

One for the process, made with the first voice and gone with the last. It is, in this order: the clock if `set_silent(true)` was called, the mixer that `set_mixer()` was given, a
mixer of our own on the default device, and the clock again if the machine has no device or `nue_init()` was not called (the log says so). The clock is a mixer that nobody hears,
rendered by a `Ticker` 200 times a second, so a console without sound runs at the pace of one with it. `set_silent()` and `set_mixer()` count for voices made afterwards; those that
play stay where they are.

A voice always gives the mixer its own number of channels at its own rate. NUE's mixer resamples along straight lines and knows few layouts, which is enough for effects and not
for the whole sound of a console; what is folded and resampled here passes it unchanged.

### Pull

`fill` gets whole blocks of `block_frames` frames, silent before it writes, on the device's thread. What the device does not need of a block waits for its next request, also over
`stop()` and `start()`. With equal rates and channels the samples arrive bit by bit as they were. After `stop()`, and after the end of the object, `fill` is not running: both wait for
it. For that reason `fill` must not wait for whoever calls `stop()`, and nothing in it may call NUE's mixer (its lock is held). `stop()` from inside `fill` is allowed and does not
wait; what the mixer has not taken of that block yet waits for the next `start()`. Ending the object from inside `fill` is not allowed.

`latency_frames()` is what the device says of itself, and 40 frames more where the rates differ.

### Push

`push()` never waits and never takes a lock: one thread writes into the ring, the mix thread reads. The wanted length of the ring is `latency_ms`, but never less than 1.4 times
the longest push and one request of the device together: with less it would run dry between two of them, or while the speed is still being learnt. After a long push (films) the wanted
length goes back by 4 ms for each second.

* **Beginning**: silence until the ring has its wanted length. A sound that is shorter than that, with nothing after it, is played when it has waited as long.
* **Empty**: silence, counted in `silent` in frames of the console's rate from the first sound on, and the same beginning again.
* **Full** (twice the wanted length): the oldest frames go until the wanted length is left, counted in `lost`. The writer does this without waiting for the reader, which notices.
* In all three the step in the wave is taken out and given back over 128 frames (under 3 ms), so there is no click.

**How it settles.** Each request of the device measures the ring. Its average over some hundred milliseconds goes to a controller with a proportional part (a deviation of 40 % of the
wanted length is taken back at full speed) and an integral part, which learns how far the clocks are apart; the result is the speed, 0.995 to 1.005. With 40 ms, pushes of 256
frames and requests of 480, a console that is 0.3 % too fast makes the ring 8 ms longer in the first seconds; it is back within 1 ms after half a minute and stays there. From one
request to the next the speed changes by less than 0.01 %, far below what can be heard. Shorter rings settle faster, in proportion. What was learnt of the clocks stays after
silence and after lost sound. A console that is off by more than half a percent is played at the limit, and the rest is lost or silent and counted.

**Rates.** Every frame in the ring has the rate it was made at, so `set_rate()` counts from the next push and is heard when that push is heard, in the middle of a sound. For 16
frames around the change the curve is drawn as if the frames lay equally far apart: at 500 Hz that is an error of 0.2 % between 32 and 48 kHz, and 1 % between 22 and 96. A rate below
1000 Hz or above 384000 is refused with a line in the log and the old one stays.

**Resampling.** 16 samples to each side, stretched where the source is faster than the mixer (as far as 96 kHz at 44.1; beyond that the highest tones fold back). Images and what folds
back stay 64 dB below the tone or lower. It is late by 40 frames always, so that a new rate does not move the sound. NUE has a resampler of its own in `nue::audio`; it takes one
rate for a whole stream and comes with every decoder, and this one needs a rate for each frame.

**Levels** are for the left and the right side, 0 to 16, and reach a new value in steps of 1/256 for each frame. The centre has half of each. Values that are no number are ignored.

### Channels

1, 2, 4, 6 and 8, in the order of the contract. A channel that the mixer has too stays as it is. The others go at -3 dB where they are nearest: the centre to both front speakers, back and
side into each other or into the front. The low channel is left out where there is no speaker for it. Six and eight channels in two are halved, as NUE's own mixer does. One channel is
heard on both sides as loud as it is. `output_channels()` tells a console what it would be heard on, for those that fold their sound themselves.

Samples that are infinite or no number become silence, because one of them would stay in every filter after it.

### Ticker

Tick *n* is due at the start plus *n* periods, never before. After a late one the next follow at once; of what is more than 100 ms late whole ticks are left out, and the others stay on
the same beat. Its end waits for a tick at work. The thread asks for a high priority and does without when the system refuses. On Windows it waits with a high-resolution timer, because
the usual wait is rounded up to 15.6 ms.

## Accepted and ignored

* A part of a frame at the end of a push is left out.
* `create()` returns null, with a line in the log, for other numbers of channels, rates out of range, blocks of no frames or of more than 65536, and an empty `fill`.
* `latency_ms` is taken between 1 and 1000.

## What to know

* Voices end before `nue_shutdown()` and before the port's own mixer. After it they are silent and may still be ended; but a mixer that the port ended while voices were on it must not
  be followed by a new one until they are gone, because the new one may lie at the same address.
* While NUE pauses its sound in the background (phones), the mixer asks for nothing: a `Pull` console waits, a `Push` ring is full and loses its oldest sound, which is counted.
* A mixer that a port renders by hand does not say how much it asks for at once; 10 ms are assumed. A port that asks for more gives a longer `latency_ms`.

## Missing

Nothing of the contract. No sound of a console has gone through it yet, and nobody has listened to it: the tests look at the samples.

## Tests

`tests/legacy/host_sound`, in the workflow `legacy-ppc` on Linux x64, Linux ARM64 and Windows x64. Most render the mixer by hand, so time is what the test says it is.

| Test | What it would find |
|---|---|
| `test_pull` | blocks of 256, 144, 1 and 5000 frames against requests from 1 to 4096: a frame missing, twice or out of order; the rest of a block lost over a pause; `fill` at work after `stop()` or after the end; a wrong tone at another rate |
| `test_push` | a beginning before the ring is filled, integers and floats that differ, a bent ramp, lost and silent frames that do not add up, a click when it runs over, runs dry or changes its rate, levels that jump |
| `test_drift` | ten minutes of virtual time with a console 0.3 % too fast and one too slow: a ring that leaves its length, a frame lost or missing, a speed that jumps; 0.45 % with large blocks, 0.49 % with the shortest ring; 2 %, which cannot be held |
| `test_resampler` | level and noise of tones at ten pairs of rates, folding back, a new rate that begins at another frame than its own |
| `test_ring` | which frames go when it is full; two threads and three million frames: a frame of two halves, one lost without being counted |
| `test_layout` | every channel on every speaker, and the levels by side |
| `test_ticker` | the count over 300 ms, a slow tick caught up, 300 ms of which 200 are left out, ticks before their time or after the end |
| `test_output` | the pace of the clock and of NUE's null device, one mixer for all, the port's mixer, voices that outlive their mixer |
| `test_threads` | everybody at once |

The checks of real time have ten tries each, because the machines of the workflow are shared.

For Android ARM64 the module is only compiled. A real sound device has not been part of any test: the machines of the workflow have none, and `test_output` uses NUE's null device,
which asks in real time and is heard by nobody.
