# ps4/gfx: video out, command streams, shaders

The console has no graphics API: a title writes the packets of its GPU itself (PM4) and hands over shaders in the GPU's machine code (GCN). This module interprets both and draws through
the Level B of Direct3D 11.X (`nue_legacy/d3d11x/gpu.hpp`), whose adapter over NUE's bgfx is the output and whose `NullGpu` is what the tests draw on.

```
 title: packets in its own memory              libSceVideoOut, libSceGnmDriver
        |                                              video/, driver/
        v                                                  |
 pm4/   command processor: registers, waits, labels, queues, the constant engine       command_processor.hpp
        |
 render/ Backend: state, descriptors, resources in the title's memory, shader cache     descriptors.hpp, registers.hpp
        |                              \
 d3d11x::Gpu (bgfx, null)               gcn/  decode, fetch shaders, SPIR-V             gcn.hpp          target nue::legacy_ps4_gcn
```

## Coverage

| | State |
|---|---|
| Descriptors of buffers, textures and samplers; texel formats | written, tested with words made by hand |
| Video out, driver functions, command processor, draws, shaders | declared only. A submission does nothing, and what the title waits for happens at once |

## Tests

`descriptors`.
