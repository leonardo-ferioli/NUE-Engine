// The estimates of four lanes at once: rare enough, and long enough, not to stand in the generated code.
#include "nue_legacy/x86/sse.h"

namespace nue::legacy::x86 {

X86Xmm sse_rcpps(const X86Xmm& s) {
    X86Xmm r;
    for (unsigned n = 0; n < 4; ++n) r.f[n] = sse_reciprocal(s.f[n]);
    return r;
}

X86Xmm sse_rsqrtps(const X86Xmm& s) {
    X86Xmm r;
    for (unsigned n = 0; n < 4; ++n) r.f[n] = sse_reciprocal_root(s.f[n]);
    return r;
}

}  // namespace nue::legacy::x86
