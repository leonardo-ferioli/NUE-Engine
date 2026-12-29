// How much of a sound is one pure tone, and whether it goes on without a break.
#pragma once
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

inline constexpr double kTurn = 6.283185307179586;

struct Tone { double level = 0, rest = 0; /* of everything that is not the tone, against the tone, in dB */ };

// The tone of `turns` cycles for each frame that fits best (least squares), and what is left without it.
inline Tone fit(std::span<const float> sound, double turns) {
    double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0, xx = 0;
    for (size_t i = 0; i < sound.size(); ++i) {
        const double s = std::sin(kTurn * turns * double(i)), c = std::cos(kTurn * turns * double(i)), x = sound[i];
        ss += s * s; cc += c * c; sc += s * c; xs += x * s; xc += x * c; xx += x * x;
    }
    const double d = ss * cc - sc * sc, a = (xs * cc - xc * sc) / d, b = (xc * ss - xs * sc) / d;
    double rest = 0;
    for (size_t i = 0; i < sound.size(); ++i) {
        const double r = sound[i] - a * std::sin(kTurn * turns * double(i)) - b * std::cos(kTurn * turns * double(i));
        rest += r * r;
    }
    const double level = std::sqrt(a * a + b * b), tone = level * level / 2 * double(sound.size());
    return {level, tone > 0 ? 10 * std::log10(rest / tone + 1e-30) : 0};
}

// The sharpest bend in it. A tone of level L that turns by w for each frame bends by L * w * w at most.
inline double sharpest(std::span<const float> sound) {
    double most = 0;
    for (size_t i = 2; i < sound.size(); ++i) most = std::fmax(most, std::fabs(double(sound[i]) - 2 * double(sound[i - 1]) + double(sound[i - 2])));
    return most;
}

// The largest step in it: a tone of level L that turns by w for each frame has L * w at most, a click about its own height.
inline double steepest(std::span<const float> sound) {
    double most = 0;
    for (size_t i = 1; i < sound.size(); ++i) most = std::fmax(most, std::fabs(double(sound[i]) - double(sound[i - 1])));
    return most;
}

// Cycles for each frame, by the places where it goes upwards through nothing.
inline double turns_of(std::span<const float> sound) {
    double first = -1, last = -1;
    int cycles = -1;
    for (size_t i = 1; i < sound.size(); ++i) {
        if (!(sound[i - 1] < 0 && sound[i] >= 0)) continue;
        last = double(i) - sound[i] / (double(sound[i]) - sound[i - 1]);
        if (first < 0) first = last;
        ++cycles;
    }
    return cycles > 0 ? cycles / (last - first) : 0;
}
