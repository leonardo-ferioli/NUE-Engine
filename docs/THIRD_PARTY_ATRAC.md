# Third-party code in the ATRAC decoders (`src/legacy/atrac`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md).

## Brought in

Nothing.

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| FFmpeg (`libavcodec/atrac3plus.c`, `atrac3plusdsp.c`, `atrac3plus_data.h`, `atrac3.c`, `atrac3data.h`, `atrac.c`) | LGPL-2.1-or-later | the only open description of both bitstreams |

## Data tables

The numbers a decoder shares with every other one because the format fixes them: code tables, scale factors, windows, filter coefficients. Each row says where the
numbers were read and what they are, as [THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md) does for WMA and XMA.

| Table | In the tree | Read in | Why it is a fact of the format |
|---|---|---|---|

## For the owner

- The decoders are to be written from the bitstream, in a structure of our own; whether number tables read in an LGPL project may be used is the same question as with
  WMA and XMA.
