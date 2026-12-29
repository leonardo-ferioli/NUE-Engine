# host_video: the place for a video decoder

The consoles of this family decode films with a library of the system (`cellVdec` on PlayStation 3, `h264` on Wii U). NUE has no decoder for H.264, MPEG-2 or DivX: each one brings a
licence or a patent question that is the port's to answer. This module is the place where a port plugs one in, and what stands there until it does: a decoder that reads the headers
and gives black pictures of the right size, in the right order, at the right times, so that a game goes on after its film. The contract is
`include/nue_legacy/host_video/decoder.hpp`.

| Function | What it gives |
|---|---|
| `read_h264`, `read_mpeg2`, `read_mpeg4` | what the headers of a stream say, for the memory and the timing that a console's library answers before the first picture |
| `unit_type` | I, P or B, from the first slice or picture header of a unit |
| `make_decoder` | the port's decoder, or a black one |
| `set_decoder` | where the port gives its own |
| `black_decoder` | a black one in any case |

## Wrapping the decoder of the system

Most systems have one, and most of them work alike: a unit goes in with a time, and pictures come out some units later, in the order they are shown, each with the time of its unit.
`system` stands for it here. This is `Wrapped` of `tests/legacy/host_video/test_wrap.cpp`, which runs against a stand-in for such a system:

```cpp
class Wrapped final : public Decoder {
    System system;
    std::map<int64_t, std::pair<int64_t, uint64_t>> given;                      // time and user of the units that are inside
    int64_t number = 0;
    std::vector<uint8_t> u, v;

    void show(const Out& out) {
        while (const auto f = system.receive()) {
            u.resize(f->uv.size() / 2), v.resize(f->uv.size() / 2);
            for (size_t i = 0; i < u.size(); ++i) u[i] = f->uv[2 * i], v[i] = f->uv[2 * i + 1];
            Picture p;
            p.width = p.crop_width = f->width, p.height = p.crop_height = f->height;
            p.y = f->y, p.u = u, p.v = v, p.y_pitch = f->pitch, p.uv_pitch = f->pitch / 2;
            std::tie(p.time, p.user) = given[f->time];
            given.erase(f->time);
            out(p);
        }
    }

public:
    bool decode(std::span<const uint8_t> unit, int64_t time, uint64_t user, const Out& out) override {
        given[++number] = {time, user};
        const bool good = system.submit(unit, number);                          // its number goes in as its time: not every unit has a time
        show(out);
        return good;
    }
    void flush(const Out& out) override { system.drain(), show(out); }
    void reset() override { system.flush(), given.clear(); }
};
```

Before the first console is started:

```cpp
set_decoder([](Codec codec) -> std::unique_ptr<Decoder> {
    if (codec == Codec::H264) return std::make_unique<Wrapped>();
    return nullptr;                                                         // black pictures
});
```

`set_decoder()` counts for decoders that are made afterwards. The function is called on the thread that opens the film, on several at once if a game does that, and without a lock.

What differs between the systems. None of this has been tried from here:

* **Android**, `AMediaCodec`: takes the units as they are and works as above. `receive()` is `AMediaCodec_dequeueOutputBuffer`, and the pitch comes with the output format.
* **Windows**, the H.264 decoder of Media Foundation: the same, with NV12.
* **Apple**, VideoToolbox: wants lengths in front of the units instead of start codes and the parameter sets apart, and does not promise the order. Pictures wait in the wrapper then: one is
  shown when more than `StreamInfo::reorder_frames` are waiting, the earliest first.
* **Linux** has none that is always there. A library that a port links brings its own licence.

## What is here

| Folder | What it does |
|---|---|
| `bits/` | start codes, bits, exponential Golomb codes, the escapes of H.264, fractions in lowest terms |
| `h264/` | sequence and picture parameter sets, annex E, the levels, slice headers as far as the marking of references, picture order counts of all three kinds |
| `mpeg/` | sequence headers of MPEG-1 and MPEG-2 with their extensions, video object layers of MPEG-4 part 2 (DivX), and the headers of their pictures |
| `black/` | the black decoders: which picture is shown next, and the picture itself |

### Reading

All of it follows ITU-T H.264 (7.3, 7.4, 8.2.1, annexes A, B and E), H.262 (6.2, 6.3) and ISO/IEC 14496-2 (6.2.3). What is not needed for `StreamInfo` or for the order is read over at its
length. A header that is cut, that breaks a rule on the way or that asks for more macroblocks than the largest level has gives `false`, and nothing is read past the end of the bytes.

`reorder_frames` is what the stream says (`max_num_reorder_frames`). When it does not, it is what the standard assumes: 0 for streams that are shown as they are decoded and for the
profiles with I pictures only, else as many pictures as the level has room for at this size. For the MPEGs it is 1, or 0 with `low_delay`.

### Black pictures

* **Order, H.264**: a picture waits until more than `reorder_frames` are waiting; then the first of them is shown. The first is the one with the lowest picture order count. If two have the
  same count, or one has none because its parameter sets did not come, their times decide; if one has no time either, the order in which they came.
* **Order, the MPEGs**: a B picture is shown at once, every other one when the next that is no B picture arrives.
* An IDR picture, and one that tells the decoder to forget all before it (operation 5), first shows what was waiting.
* **Fields**: the two fields of a frame are one picture, in one unit or in two, with the time and the user of the first. A field whose other half does not come is a picture too.
* A picture keeps the size it was decoded with, also when the stream changes its size while it waits.
* `false` means damage: no start code, a broken header, a picture without a size. A picture that can still be placed comes out all the same. Units with only parameter sets give `true` and
  no picture.
* `reset()` forgets the pictures and keeps the parameter sets, because a film that goes on at another place does not always bring them again.
* The first black decoder that `make_decoder()` gives for each codec writes a line to the log that says so and names `set_decoder()`.

## Different from a decoder

* `no_output_of_prior_pics_flag` is ignored: the pictures that it would drop are shown.
* Black is 16 and 128 also for streams with full range, where it is a very dark grey.
* Slices are not decoded, so damage in them is not noticed.
* A gap in the frame numbers makes no pictures. A decoder that hides lost pictures would show something in their place.

## Accepted and ignored

Supplemental messages, delimiters, auxiliary pictures, other views (MVC) and layers (SVC), user data, group headers. Two pictures packed into one unit of DivX, as some files for the PC have
them, count as one.

## Missing

Nothing of the contract. No real decoder has been plugged in, and no film of a game has gone through it: all streams of the tests but four parameter sets are written by the tests themselves.

## Tests

`tests/legacy/host_video`, in the workflow `legacy-ppc` on Linux x64, Linux ARM64 and Windows x64; for Android ARM64 the module is only compiled. `bit_writer.hpp`, `h264_text.hpp` and
`mpeg_text.hpp` write streams field by field; `edge.hpp` puts them against a page that must not be read.

| Test | What it would find |
|---|---|
| `test_bits` | numbers of every length and code that do not come back, also with escapes in between; a read past the end that is not noticed; a start code missed or invented |
| `test_h264_sets` | sizes, crops for every chroma format and for fields, scaling lists of every kind, the three order types, timing, colours, levels; four parameter sets that the kit did not write; every set cut at every byte; twenty thousand damaged ones |
| `test_h264_order` | I P B B, B pictures that others need, wrapping counts and frame numbers, IDR and operation 5 behind lists and weights, fields, missing times and parameter sets, and 300 films with groups in any order |
| `test_mpeg_headers` | the same for MPEG-1, MPEG-2 and MPEG-4: sizes, rates, shapes, matrices, cut at every byte, damage |
| `test_mpeg_order` | I P B B and open groups in both, `low_delay`, fields |
| `test_unit_type` | every kind of slice and picture |
| `test_black` | the planes, a size that changes, damaged units, units cut at every byte, 400 films with damage |
| `test_make_decoder` | a port's decoder that is not used, or used when it should not be; the line in the log missing or repeated; threads |
| `test_wrap` | the example above |
