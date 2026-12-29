// The cryptographic extension: AES, SHA-1, SHA-256. Its long multiplication without carries is pmull, in wide.cpp; crc32 works on general registers and is integer.cpp's.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {

bool emit_crypto(Writer& w, const Insn& i) {
    using enum A64Op;
    enum class Takes : uint8_t { N, DN, DNM };
    struct Row { A64Op op; const char* name; Takes takes; };
    static constexpr Row kTable[] = {
        {AESE, "aese", Takes::DN},          {AESD, "aesd", Takes::DN},          {AESMC, "aesmc", Takes::N},             {AESIMC, "aesimc", Takes::N},
        {SHA1C, "sha1c", Takes::DNM},       {SHA1P, "sha1p", Takes::DNM},       {SHA1M, "sha1m", Takes::DNM},           {SHA1H, "sha1h", Takes::N},
        {SHA1SU0, "sha1su0", Takes::DNM},   {SHA1SU1, "sha1su1", Takes::DN},    {SHA256H, "sha256h", Takes::DNM},       {SHA256H2, "sha256h2", Takes::DNM},
        {SHA256SU0, "sha256su0", Takes::DN}, {SHA256SU1, "sha256su1", Takes::DNM},
    };
    for (const Row& r : kTable) {
        if (!i.is(r.op)) continue;
        w.line("c.v[{}] = a64_{}({}c.v[{}]{});", rd(i), r.name, r.takes == Takes::N ? "" : v(rd(i)) + ", ", rn(i), r.takes == Takes::DNM ? ", " + v(rm(i)) : "");
        return true;
    }
    return false;
}

}  // namespace nue::legacy::arm::tool::a64::simd
