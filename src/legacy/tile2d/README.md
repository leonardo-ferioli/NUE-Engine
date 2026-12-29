# legacy_tile2d: the 2D engine that the Game Boy Advance and the Nintendo DS have in common

`nue::legacy_tile2d`, option `NUE_WITH_LEGACY_TILE2D` (off). It draws a line at a time into arrays, asks for no memory and keeps no state. It knows no register and no address:
`gba/gfx` and `nds/gfx` read theirs, say what a layer is on this line, and get colours back.

| File | What |
|---|---|
| `text.cpp` | layers of tiles that scroll: 16 and 256 colours, mirrored tiles, maps of one, two or four blocks, extended palettes |
| `affine.cpp` | turned and scaled layers over the four kinds of surface: byte maps, 16-bit maps, bitmaps with a palette, bitmaps with colours |
| `object.cpp` | what an entry of object memory says, and where the pixels of its picture lie |
| `objects.cpp` | the 128 objects of a line: which part of each is seen, turning, the time that the Game Boy Advance has |
| `canvas.hpp`, `canvas.cpp` | the line they are drawn on, eight pixels at a time: who is in front, the object window, mosaic across the line |
| `windows.cpp` | which layers each pixel may show |
| `compose.cpp` | the two uppermost pixels of each place |
| `effects.hpp`, `effects.cpp` | blending and brightness between them: one sum for all effects, with weights that a line looks up |
| `tiles.hpp` | a row of a tile as eight numbers, mosaic across a line |

## Where the two consoles differ

| | Game Boy Advance | Nintendo DS | Said by |
|---|---|---|---|
| Screen | 240 pixels | 256 | `width`, `ObjectRules::screen_width` |
| Background memory | 64 KiB; what a tile number reaches past it is a hole | up to 512 KiB, put together from banks | the pages of the `View` |
| Turned layers | byte maps; bitmaps of modes 3 to 5 | also 16-bit maps, and bitmaps up to 512 x 1024 | `Surface` |
| Colour bitmaps | every pixel is there | bit 15 says which | `AffineLayer::alpha_bit` |
| Palettes of 256 colours | one | one, or 16 extended ones for each layer | `Palette::extended` |
| Objects in a sheet | leave it at the right and go on at the left; with 256 colours bit 0 of the number is ignored | numbers add up | `strict_sheet` |
| Objects one tile after the other | 32 bytes a number | 32, 64, 128 or 256 | `tile_unit` |
| Bitmap objects | none: mode 3 shows nothing | yes, with an alpha of their own | `bitmaps`, `bitmap_unit`, `bitmap_sheet` |
| Objects in bitmap modes | numbers below 512 show nothing | all | `first_tile` |
| Objects that reach past line 255 | are seen at the top only | at both ends | `top_only` |
| Time for objects | 1,210 cycles a line, 954 when H-blank is left free | no limit is reached | `cycles` |
| A hole of an object | gives its priority to what lies there | does nothing | `order_by_priority` |
| Inside | five bits a channel, six for green | six bits a channel | `compose`, `compose_wide` |
| 3D picture | none | takes the place of background 0, with an alpha for each pixel | `compose_wide`'s `picture`, or `alpha0` |

`ObjectRules{}` is the Game Boy Advance, `nintendo_ds_objects()` the Nintendo DS.

**Who is in front.** Of two objects at one place both consoles show the one with the lower priority number, and of two with the same the one that comes first in object memory.
Some descriptions say that on the Game Boy Advance the place in object memory decides alone. What was measured there says otherwise, and explains what they saw: when a later
object of a lower priority number has a hole over a pixel of an earlier one, the pixel keeps its colour and takes the hole's priority. So it comes in front of backgrounds that it
should be behind, and a third object of that priority no longer covers it. Holes of the object window do the same.

## What the caller does

- **Holes at the end of memory.** On the Game Boy Advance backgrounds read nothing from 64 KiB on: a `View` of eight pages whose last four are null says so. Objects get a `View`
  of their own that begins at theirs (two pages).
- **Turned layers** step from line to line outside: `x` and `y` are those of this line's first pixel. With mosaic they are those of the first line of its block.
- **Mosaic in the middle of a picture.** The consoles count the lines of a block and compare. A caller that wants the same when a game changes the height gives `Mosaic::row`.
- **Windows by lines.** `top` and `bottom` are compared as if they had held for the whole picture. The consoles open and close at the moment the line passes an edge; a caller
  that follows this itself gives `top` 0 and `bottom` 256 while it is open.
- **The time of the line** at which registers and palettes hold is the caller's: everything here is as of the call.
- **Extended palettes without a bank** read as black, so they need 16 x 256 zeros, not null: null means that the layer does not use them.

## How it differs from the consoles

- A `Line` has 15 bits of colour, and bit 15 says that there is something. The Game Boy Advance takes bit 15 of a palette entry as a sixth, lowest bit of green for blending. Here it
  counts as 0; a blended green can come out one lower when a game sets that bit.
- Blending and brightness round as was found on the consoles, not cut off as the usual formulas say: white and black by halves give red 16 and not 15.
- The time of objects is counted as a whole for each object. The console fetches two cycles ahead of what it draws; which pixels of the object at which the time ends are still seen
  can be off by a few.
- An object's mosaic at the last pixels of a line, where the block is not complete, shows the block's first pixel, as everywhere.
- The backdrop is never blended with itself, though both of its target bits are set. Sources disagree here, and no measurement was found.
- Not here, because these are no layers: capture of the picture, master brightness, the main memory and video memory display modes of the Nintendo DS (`nds/gfx`), green swap of the
  Game Boy Advance (`gba/gfx`).

## Tests

`tests/legacy/tile2d`, no game needed. `test_text`, `test_affine`, `test_objects` and `test_compose` hold lines written out by hand: mirrored tiles, the borders of every surface,
the order of map blocks, mosaic at odd scroll, objects half outside at each side, equal priorities, windows round the edge, sums that are more than there is, brightness 16.
`test_against_slow` compares 28,000 random lines with a second engine (`slow.hpp`) that goes pixel by pixel and shares no code with this one. `test_speed_*` draw 200,000 lines with
four text layers and 128 objects, part by part and all together, and check that none of them asks for memory.
