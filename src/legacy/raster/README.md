# The renderer of the command streams

The chips of older consoles had no API and no shaders. Each console's graphics layer interprets its own stream and draws through this module: textures, one kind of vertex, pixel programs made of a
few operations, passes, copies, reading back. PlayStation, PlayStation 2, PSP and Nintendo 64 use it, and Dreamcast, Saturn and Game Boy after them.

| Header | What | State |
|---|---|---|
| `raster/types.hpp`, `program.hpp`, `device.hpp` | the interface: `Device`, `PixelProgram`, `ProgramBuilder` | written |
| `raster/null.hpp` | `NullDevice`: hashes every call, keeps uploads, reports mistakes | written, tested (`nue_test_legacy_raster_null`, `_program`) |
| `raster/screen.hpp` | `Screen`: shows a picture that the CPU made | written, tested |
| `raster/software.hpp` | the device that draws on the CPU, the reference for pixels | declared |
| `raster/surfaces.hpp` | `TextureCache`, `TargetPool`: pictures that live in guest memory | declared |
| `raster/bgfx/device.hpp` | the module `nue_legacy_raster_bgfx`: NUE's bgfx | declared |

Another family uses it with `include(src/legacy/mips/cmake/NueLegacyModules.cmake)` and `nue_legacy_require(raster)` in its own `consoles.cmake`, and links `nue::legacy_raster`.
