// What a texture stage has read, as bytes. The console's formulas are about the bytes of a texel: signs, the vectors of the dot products, the shifts of a bump map.
#pragma once
#include "fragment/writer.hpp"

namespace nue::legacy::xbox::gfx::frag {

struct Texel {
    Val raw;                                                        // as it was delivered (texture_view.hpp): 0 to 1
    uint8_t inverted = 0;                                           // channels whose byte has its highest bit inverted
};
Val unsigned_bytes(const Texel& t);                                 // 0 to 255
Val signed_bytes(const Texel& t);                                   // -128 to 127
Val with_signs(const Texel& t, uint32_t signs);                     // the four channels as the combiners get them; `signs`: which of them are signed

// The vector of a dot product, by the mapping of its stage.
Val dot_vector(const Texel& t, uint32_t mapping);
// The two 16-bit numbers in a texel, 0 to 65535: alpha and red, green and blue.
Val high_word(const Texel& t);
Val low_word(const Texel& t);

}  // namespace nue::legacy::xbox::gfx::frag
