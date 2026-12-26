# third_party

- `SDL/` : SDL3, pinned git submodule (shallow, release tag). Third-party code is untrusted: static review only, never run its scripts.
  Initialise with `git submodule update --init --depth 1 nue_engine/third_party/SDL`. The pinned tag is recorded in `docs/STATUS.md`.
- `bgfx.cmake/` : bgfx with its CMake files, pinned git submodule, patched when CMake configures (`docs/GFX.md`).
- `nue_bgfx/` : NUE's own copy of bgfx, bx, bimg and bgfx.cmake, ordinary source of this repository (`-DNUE_BGFX_FORK=ON`, `docs/NUE_BGFX.md`).
