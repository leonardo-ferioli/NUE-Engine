// SOFA (AES69) HRTF loading through libmysofa (BSD-3, src/audio/third_party/mysofa; zlib for the compressed chunks). The result is the flat direction list that
// nue_spatial_set_hrtf takes: azimuth (0 front, + right, degrees), elevation, and a left and right impulse response per direction.
#include "nue/audio_spatial.h"
#include "nue/core.h"

#include "mysofa.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

extern "C" {

NUE_API nue_result NUE_CALL nue_hrtf_load_sofa(const void* data, size_t size, nue_hrtf_set* out) {
    if (!data || !size || !out) return NUE_ERR_INVALID_ARGUMENT;
    std::memset(out, 0, sizeof(*out));
    out->struct_size = sizeof(*out);
    int err = 0;
    MYSOFA_HRTF* h = mysofa_load_data(static_cast<const char*>(data), size, &err);
    if (!h) return err == MYSOFA_NO_MEMORY ? NUE_ERR_OUT_OF_MEMORY : NUE_ERR_CORRUPT;
    nue_result result = NUE_OK;
    do {
        if (mysofa_check(h) != MYSOFA_OK) { result = NUE_ERR_CORRUPT; break; }
        if (h->R != 2 || h->M == 0 || h->N == 0 || h->DataSamplingRate.elements < 1 || h->DataIR.elements < size_t(h->M) * 2 * h->N) { result = NUE_ERR_UNSUPPORTED; break; }
        mysofa_tospherical(h);                                           // az (0..360, counter clockwise), el, radius
        const float* sp = h->SourcePosition.values;
        float rmin = 1e30f;
        for (unsigned m = 0; m < h->M; ++m) rmin = std::min(rmin, sp[m * 3 + 2]);
        std::vector<unsigned> keep;                                     // one distance only: the nearest measurement shell
        for (unsigned m = 0; m < h->M; ++m) if (sp[m * 3 + 2] <= rmin * 1.05f + 1e-3f) keep.push_back(m);
        const uint32_t n = h->N, count = uint32_t(keep.size());
        const size_t bytes = (size_t(count) * 2 + size_t(count) * 2 * n) * sizeof(float);
        float* block = static_cast<float*>(nue_alloc(bytes, 16));
        if (!block) { result = NUE_ERR_OUT_OF_MEMORY; break; }
        out->azimuth_deg = block;
        out->elevation_deg = block + count;
        out->irs = block + size_t(count) * 2;
        for (uint32_t i = 0; i < count; ++i) {
            const unsigned m = keep[i];
            float az = -sp[m * 3 + 0];                                   // SOFA azimuth grows to the left, ours to the right
            while (az > 180.0f) az -= 360.0f;
            while (az <= -180.0f) az += 360.0f;
            out->azimuth_deg[i] = az;
            out->elevation_deg[i] = sp[m * 3 + 1];
            std::memcpy(out->irs + size_t(i) * 2 * n, h->DataIR.values + size_t(m) * 2 * n, size_t(2) * n * sizeof(float));
        }
        out->count = count;
        out->ir_frames = n;
        out->sample_rate = uint32_t(h->DataSamplingRate.values[0] + 0.5f);
    } while (false);
    mysofa_free(h);
    return result;
}

NUE_API void NUE_CALL nue_hrtf_free(nue_hrtf_set* set) {
    if (!set) return;
    nue_free(set->azimuth_deg);                                          // one block holds the three arrays
    std::memset(set, 0, sizeof(*set));
    set->struct_size = sizeof(*set);
}

NUE_API nue_result NUE_CALL nue_spatial_set_hrtf_sofa(nue_spatial s, const void* data, size_t size) {
    nue_hrtf_set set;
    nue_result r = nue_hrtf_load_sofa(data, size, &set);
    if (NUE_FAILED(r)) return r;
    if (set.ir_frames > 1024) {                                          // very long HRIRs: the direct FIR of the renderer would be too heavy
        nue_hrtf_free(&set);
        return NUE_ERR_UNSUPPORTED;
    }
    r = nue_spatial_set_hrtf(s, set.azimuth_deg, set.elevation_deg, set.irs, set.count, set.ir_frames, set.sample_rate);
    nue_hrtf_free(&set);
    return r;
}

}  // extern "C"
