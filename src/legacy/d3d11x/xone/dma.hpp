// The console's copy engines (DeviceX::CreateDmaEngineContext): contexts of their own that copy and fill next to the rest of the GPU's work.
#pragma once

namespace nue::d3d11x::xone {
void* make_dma_context();           // for the title, with one reference
}
