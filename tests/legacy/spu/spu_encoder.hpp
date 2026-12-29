// A small ADPCM encoder for the tests: for every block it tries all filters and shifts, with a decoder of its own in the loop, and keeps what comes nearest. The first block uses filter 0, so that a sound that goes
// back to it does not depend on what was played before.
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace spu_test {

inline int predicted(int filter, int older, int old) {
    static constexpr int kOld[5] = {0, 60, 115, 98, 122}, kOlder[5] = {0, 0, -52, -55, -60};
    const double sum = std::floor(old * kOld[filter] / 32.0) + std::floor(older * kOlder[filter] / 32.0);
    return int(std::floor(sum / 2));
}

inline int clipped(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

// `samples`: a multiple of 28. The flags are 0, but 4 in the first block and 3 in the last one when it is to be a loop.
inline std::vector<uint8_t> encode(const std::vector<int>& samples, bool loop) {
    std::vector<uint8_t> out;
    int older = 0, old = 0;
    const size_t blocks = samples.size() / 28;
    for (size_t block = 0; block < blocks; ++block) {
        uint8_t best[16] = {};
        double best_error = -1;
        int best_older = 0, best_old = 0;
        for (int filter = 0; filter < (block == 0 ? 1 : 5); ++filter) {
            for (int shift = 0; shift <= 12; ++shift) {
                uint8_t bytes[16] = {};
                bytes[0] = uint8_t((filter << 4) | shift);
                const int unit = 0x1000 >> shift;
                int before_that = older, before = old;
                double error = 0;
                for (size_t i = 0; i < 28; ++i) {
                    const int wanted = samples[block * 28 + i], prediction = predicted(filter, before_that, before);
                    int nibble = int(std::lround(double(wanted - prediction) / unit));
                    nibble = nibble < -8 ? -8 : nibble > 7 ? 7 : nibble;
                    const int made = clipped(nibble * unit + prediction);
                    bytes[2 + i / 2] = uint8_t(bytes[2 + i / 2] | ((nibble & 15) << (i % 2 * 4)));
                    error += double(wanted - made) * (wanted - made);
                    before_that = before;
                    before = made;
                }
                if (best_error >= 0 && error >= best_error) continue;
                best_error = error;
                best_older = before_that;
                best_old = before;
                for (size_t i = 0; i < 16; ++i) best[i] = bytes[i];
            }
        }
        best[1] = uint8_t(!loop ? 0 : (block == 0 ? 4 : 0) | (block + 1 == blocks ? 3 : 0));
        out.insert(out.end(), best, best + 16);
        older = best_older;
        old = best_old;
    }
    return out;
}

inline std::vector<int> sine(size_t samples, double period, double amplitude) {
    std::vector<int> out(samples);
    for (size_t i = 0; i < samples; ++i) out[i] = int(std::lround(amplitude * std::sin(6.283185307179586 * double(i) / period)));
    return out;
}

}  // namespace spu_test
