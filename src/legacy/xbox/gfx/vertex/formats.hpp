// The six ways in which the elements of a vertex array are stored.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::gfx::vtx {

enum class ElementType : uint8_t {
    ColorBytes = 0,                                                 // blue first, as Direct3D packs a colour
    NormalShorts = 1,                                               // -1 to 1
    Floats = 2,
    Bytes = 4,                                                      // 0 to 1
    Shorts = 5,                                                     // as they are
    Packed = 6,                                                     // 11, 11 and 10 bits, each -1 to 1
};

// One word of kVertexArrayFormat.
struct ElementFormat {
    ElementType type = ElementType::Floats;
    uint8_t components = 0;                                         // 0: the attribute has no array. 7: three floats that are x, y and w
    uint8_t bytes = 0;                                              // of one element
    uint32_t stride = 0;
    bool known = true;                                              // false: a type that the chip does not have
};
ElementFormat element_format(uint32_t word);

// `count` elements to vec4s that lie `step` floats apart. What the element does not have is 0, 0, 0, 1. A stride of 0 repeats the first element.
void convert_elements(const ElementFormat& format, const uint8_t* from, uint32_t stride, uint32_t count, float* to, uint32_t step);

}  // namespace nue::legacy::xbox::gfx::vtx
