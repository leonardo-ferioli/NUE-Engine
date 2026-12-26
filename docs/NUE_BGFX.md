# NUE's own bgfx (`third_party/nue_bgfx`)

NUE builds one bgfx: its own, in the repository [nue-bgfx](https://github.com/leonardo-ferioli/nue-bgfx), which is the submodule `third_party/nue_bgfx` here. It holds bgfx, bx, bimg and
bgfx.cmake with the history of the originals, and NUE's changes on top as commits. Changes to bgfx and updates of the originals are made there, never here.

| To | Do |
|---|---|
| get it | `git submodule update --init --depth 1 third_party/nue_bgfx` |
| know what NUE added (`<bgfx/nue_d3d.h>`, native passes, Vulkan work) and its limits | `third_party/nue_bgfx/nue/docs/GUIDE.md` |
| bring in what is new in the originals | `third_party/nue_bgfx/nue/docs/UPDATING.md` |
| change bgfx | commit in nue-bgfx, on a branch; build NUE against that checkout with `-DNUE_BGFX_CMAKE_DIR=<folder of nue-bgfx>`; then move the pin |
| move the pin | `git -C third_party/nue_bgfx fetch origin <commit> && git -C third_party/nue_bgfx checkout <commit>`, run the tests of the `-gfx` presets, commit `third_party/nue_bgfx` and the row of `THIRD_PARTY_GFX.md` |

The commit that NUE is pinned to must be pushed to nue-bgfx before the commit of NUE that names it: otherwise nobody else, CI included, can build.

`NUE_BGFX_CMAKE_DIR` accepts only a checkout of nue-bgfx. A project that has set it to a copy of bgfx.cmake of its own, or uses `NUE_BGFX_FORK`, `cmake/NueBgfxPatch.cmake` or
`third_party/bgfx.cmake`, removes that: they no longer exist. The API went from 166 to 178 with this; shaders in bgfx's container that were compiled before still load.
