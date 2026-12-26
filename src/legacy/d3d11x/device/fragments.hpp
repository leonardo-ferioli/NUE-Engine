// The fragment mask of a multisampled colour texture. The console's GPU can store fewer colours than samples; the mask says, pixel by pixel, which stored colour
// ("fragment") each sample shows. Titles make an ordinary view with an integer format over the texture and read it before the colours. Here every sample has a colour of
// its own, so the mask is the same everywhere: sample n shows fragment n.
#pragma once
#include "nue_legacy/d3d11x/types.hpp"
#include <map>
#include <mutex>
#include <tuple>

namespace nue::d3d11x {
class Device;

// The view asks for the mask of `r`, not for its colours.
bool wants_fragment_mask(const ViewDesc& v, const ResourceDesc& r);

class FragmentMasks {   // any thread
public:
    ResourceId get(Device& device, const ResourceDesc& r);   // a texture of that size with the mask; shared, and alive as long as the device
private:
    std::mutex mutex_;
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, ResourceId> masks_;   // width, height, samples
};

}  // namespace nue::d3d11x
