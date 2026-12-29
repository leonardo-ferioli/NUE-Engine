#include "fragment/texel.hpp"

namespace nue::legacy::xbox::gfx::frag {
namespace {

// `yes` for the channels in `mask`, `no` for the others. They are functions, so that what nobody needs is not written.
template <class Yes, class No> Val by_channel(uint32_t mask, Yes&& yes, No&& no) {
    if ((mask & 15) == 0) return no();
    if ((mask & 15) == 15) return yes();
    const Val a = yes(), b = no();
    return join({mask & 1 ? a[0] : b[0], mask & 2 ? a[1] : b[1], mask & 4 ? a[2] : b[2], mask & 8 ? a[3] : b[3]});
}

// Sixteen bits as a signed number. The middle between two values counts as the lower one, as with bytes.
Val signed_word(Val v) { return select(v >= 32767.5f, v - 65536.0f, v); }

}  // namespace

// The comparisons stand half way between two bytes: 1/255 in a texture times 255 is not exactly 1.
Val unsigned_bytes(const Texel& t) {
    const Val byte = t.raw * 255.0f;
    return by_channel(t.inverted, [&] { const Val v = byte - 128.0f; return select(v < -0.5f, v + 256.0f, v); }, [&] { return byte; });
}
Val signed_bytes(const Texel& t) {
    const Val byte = t.raw * 255.0f;
    return by_channel(t.inverted, [&] { return byte - 128.0f; }, [&] { return select(byte >= 127.5f, byte - 256.0f, byte); });
}

// A signed byte counts in 2/255: 7F is a little less than 1, and 80 a little below -1. Measured on the console.
Val with_signs(const Texel& t, uint32_t signs) {
    if (signs == 0 && t.inverted == 0) return t.raw;
    return by_channel(signs, [&] { return signed_bytes(t) * (2.0f / 255.0f); }, [&] { return unsigned_bytes(t) * (1.0f / 255.0f); });
}

Val high_word(const Texel& t) { const Val b = unsigned_bytes(t); return b[3] * 256.0f + b[0]; }
Val low_word(const Texel& t) { const Val b = unsigned_bytes(t); return b[1] * 256.0f + b[2]; }

// The bytes are taken as they lie in memory, whatever the state says about signs. Mappings 0 to 4 and 7 agree with readings from the console; 5 and 6 follow the pattern
// of 1 and 2 with 16 bits.
Val dot_vector(const Texel& t, uint32_t mapping) {
    Code& c = *t.raw.code;
    if (mapping < 4) {
        const Val b = pick(unsigned_bytes(t), {0, 1, 2});
        switch (mapping) {
            case 0: return b * (1.0f / 255.0f);
            case 1: return (b - 128.0f) * (1.0f / 127.0f);                                      // Direct3D's
            case 2: return select(b >= 127.5f, b - 255.5f, b + 0.5f) * (1.0f / 127.5f);         // OpenGL's
            default: return select(b >= 127.5f, b - 256.0f, b) * (1.0f / 127.0f);
        }
    }
    const Val words = join({high_word(t), low_word(t)});
    if (mapping == 4) { const Val v = words * (1.0f / 65535.0f); return join({v[0], v[1], c.number(1)}); }
    Val v;
    if (mapping == 5) v = (words - 32768.0f) * (1.0f / 32767.0f);
    else if (mapping == 6) v = select(words >= 32767.5f, words - 65535.5f, words + 0.5f) * (1.0f / 32767.5f);
    else v = signed_word(words) * (1.0f / 32767.0f);
    // The third component stands on the half sphere over the first two, and is 0 outside of it.
    return join({v[0], v[1], square_root(greatest(c.number(1) - dot(v, v), c.number(0)))});
}

}  // namespace nue::legacy::xbox::gfx::frag
