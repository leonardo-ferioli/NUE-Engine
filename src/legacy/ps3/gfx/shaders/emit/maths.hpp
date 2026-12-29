// Functions of numbers that both kinds of programs have. SPIR-V leaves the logarithm of 0, the root of 0 below a fraction and the like open; here they have the values
// that the NV_vertex_program and NV_fragment_program specifications give them.
#pragma once
#include "shaders/emit/writer.hpp"

namespace nue::legacy::ps3::rsx::shaders {

Id saturate(Writer& w, Id v, uint32_t n = 4);         // to [0, 1]; a NaN becomes 0
Id limit(Writer& w, Id v, float bound);               // four floats to [-bound, bound]; a NaN becomes 0
Id minimum(Writer& w, Id a, Id b, uint32_t n = 4);    // of a number and a NaN the number
Id maximum(Writer& w, Id a, Id b, uint32_t n = 4);

// Of one component each.
Id logarithm(Writer& w, Id x);                        // to base 2: of 0 minus infinity, of less a NaN
Id reciprocal_root(Writer& w, Id x, bool finite);     // of |x|; of 0 infinity, or 2^63 when it has to be finite
Id power(Writer& w, Id base, Id exponent);            // base >= 0; anything to the power of 0 is 1
Id lit(Writer& w, Id v);                              // four floats: (1, x, x > 0 ? y^w : 0, 1), x and y not below 0, w within +-128

// Four floats as a register of 16-bit floats holds them: ten bits of mantissa, the rest cut off, and infinity from 65536 on.
Id to_half(Writer& w, Id v);

Id encode_srgb(Writer& w, Id rgb);                    // three floats
Id decode_srgb(Writer& w, Id v, uint32_t n);

}  // namespace nue::legacy::ps3::rsx::shaders
