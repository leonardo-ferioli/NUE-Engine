# Requests of the PowerPC consoles to other areas

From the modules of `src/legacy/ppc/consoles.cmake`. None of them stops the work: each says what is done meanwhile.

## To `src/legacy/x360`

- **Xbox 360 as the fifth profile of `src/legacy/ppc`.** The family's recompiler starts from this one and has a decoder without GPL code, processors as profiles, a
  function table for any number of address ranges and a context whose layout does not depend on options. A profile `xenon` (32-bit mode, VMX128, 128-byte `dcbz`,
  `.pdata`) would leave one copy of the instruction printers instead of two. Meanwhile both exist, and a correction in one has to be made in the other.
- **`third_party/simde`, `fmt` and `tomlplusplus` in a place of their own**, `src/legacy/third_party/`: this family and the module of the Cell's SPUs use them from here by path.

## To `src/legacy/xone`

- **Fibers.** `kernel/fiber_switch.cpp` is private to that layer. `src/legacy/ppc/runtime/fiber.cpp` is the same file under other names. One of them could serve both.

## To `src/legacy/xone_net` and `src/legacy/xone_audio`

- **Host sockets** (`xone_net/host`) and **the output with its clock** (`xone_audio/output`) are private to those layers. Four consoles here need the same: it is in
  `src/legacy/host_sockets` and `src/legacy/host_sound`, which name no console. The two layers could stand on them.

## To the other console teams

- **`src/legacy/spu` of the MIPS consoles is the PlayStation's sound chip.** The Cell's SPUs were under the same name on this branch until `b4fd23c`; they are in
  `src/legacy/cell_spu` now, with the option, the target and the namespace. Branches that took this one before that (the ARM consoles) get the change with a merge.
- **ATRAC3plus for PSP**: `src/legacy/atrac` (`include/nue_legacy/atrac/atrac.hpp`) decodes frames and reads `.at3` headers. It fits behind the PSP's own interface.
- **Sockets, sound output, a place for a video decoder, SPIR-V with an evaluator**: `host_sockets`, `host_sound`, `host_video` and `spirv_kit` name no console.

## To `src/legacy/d3d11x`

- **The SPIR-V writer as a common module.** `spirv/module.hpp` is private to that layer; the shader translators of GX, RSX and Latte need the same thing.
  `include/nue_legacy/spirv_kit/module.hpp` is a copy of it under another namespace, next to an evaluator that runs a module on the CPU for tests. If the layer took
  its writer from there, there would be one.
- **`Gpu::create_shader` without DXBC.** It receives `TranslatedShader` and the DXBC it was made from. The modules here pass SPIR-V with an empty span; the bgfx adapter
  should say in its header that this is allowed.
- **Logic operations and dual-source blending** in `BlendDesc`: GX and RSX have both. Until then the layers approximate them and say so in their README.
- **A read-back that waits** (`map` of a staging copy) is enough for EFB peeks and RSX read-backs; a faster path for a few pixels would help GameCube games that test
  the depth buffer in every frame.

## To the texture module

- **Tiled formats of GameCube and Wii** (I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, C4, C8, C14X2, CMPR), **swizzled ones of the RSX** and **AMD's tiled layouts of the
  Wii U**: ROADMAP places such formats in the texture module. They are decoded inside the graphics modules meanwhile.

## To audio

- **ATRAC3 and ATRAC3plus decoders** for PlayStation 3 (and PSP), written as the WMA and XMA ones were: the only ones in the open are under the LGPL. They are being
  written in `src/legacy/atrac`, which knows no console and could move to `src/audio/codecs`.
- **Yamaha 4-bit ADPCM** (the Wii remote's speaker) and **DTK** (the GameCube disc's stream): about 60 lines each, in the consoles' modules meanwhile.

## To the workflows

- **`ci.yml`, `android.yml` and `nue-ios.yml` run on every push of every branch.** The branches of the console teams push often and change nothing those build, because
  every module is off by default. `paths-ignore` for `src/legacy/{ppc,cell_spu,spirv_kit,host_sockets,host_sound,host_video,atrac,dol,ps3,wiiu,wii,gamecube}/**` and their tests and headers would free the runners
  for the workflow that does build them, `legacy-ppc.yml`.
- **`ci.yml`, job `*-x360`**: it builds `nue_test_legacy_x360` and not `nue_test_legacy_x360_fast`, so the five `fast` tests are "Not Run" and the job fails, on the base
  of these branches already (run 52013725824). The missing word is `nue_test_legacy_x360_fast` in the `--target` list of its Build step.
