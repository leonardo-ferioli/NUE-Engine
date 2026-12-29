// One black picture, as large as the largest that was asked for.
#pragma once
#include "black/held.hpp"

namespace nue::legacy::host_video {

class Canvas {
public:
    void show(const Held& picture, const Out& out);

private:
    std::vector<uint8_t> luma_, chroma_;                // chroma_ is both U and V
};

}  // namespace nue::legacy::host_video
