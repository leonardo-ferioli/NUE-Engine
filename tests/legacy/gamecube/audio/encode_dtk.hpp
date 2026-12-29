// The other direction, for the tests only: every filter and every shift is tried with the decoder's own arithmetic, and the best one written.
#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace dtk {

struct Encoder {
    int64_t last[2] = {}, before[2] = {};                           // in 1/64 of a step, as the decoder has them

    // 28 stereo frames, left first.
    std::vector<uint8_t> block(std::span<const int16_t> pcm, int only_filter = -1) {
        static constexpr int64_t a[4] = {0, 60, 115, 98}, b[4] = {0, 0, -52, -55};
        std::vector<uint8_t> out(32);
        for (size_t side = 0; side < 2; ++side) {
            double best = -1;
            int64_t best_last = 0, best_before = 0;
            int best_header = 0;
            uint8_t best_steps[28] = {};
            for (int filter = 0; filter < 4; ++filter) {
                if (only_filter >= 0 && filter != only_filter) continue;
                for (int shift = 0; shift <= 12; ++shift) {
                    int64_t h1 = last[side], h2 = before[side];
                    double error = 0;
                    uint8_t steps[28];
                    for (size_t i = 0; i < 28; ++i) {
                        const int64_t expected = std::clamp<int64_t>((h1 * a[filter] + h2 * b[filter] + 32) >> 6, -0x200000, 0x1FFFFF);
                        const int64_t wanted = int64_t(pcm[2 * i + side]) * 64 - expected, unit = int64_t(4096 >> shift) * 64;
                        const int64_t step = std::clamp<int64_t>((wanted + (wanted < 0 ? -unit / 2 : unit / 2)) / unit, -8, 7);
                        const int64_t now = step * unit + expected;
                        const double off = double(now) / 64 - pcm[2 * i + side];
                        error += off * off;
                        steps[i] = uint8_t(step & 15);
                        h2 = h1;
                        h1 = now;
                    }
                    if (best >= 0 && error >= best) continue;
                    best = error;
                    best_header = filter << 4 | shift;
                    best_last = h1;
                    best_before = h2;
                    std::copy(steps, steps + 28, best_steps);
                }
            }
            last[side] = best_last;
            before[side] = best_before;
            out[side] = out[side + 2] = uint8_t(best_header);
            for (size_t i = 0; i < 28; ++i) out[4 + i] = uint8_t(out[4 + i] | best_steps[i] << 4 * side);
        }
        return out;
    }
};

}  // namespace dtk
