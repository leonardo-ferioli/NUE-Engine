#include "resample/kernel.hpp"

#include <cmath>

namespace nue::legacy::host_sound {
namespace {
constexpr double kPi = 3.14159265358979323846;
// How steep and how quiet: images and what folds back stay 66 dB below a tone of up to 20 kHz at 48 kHz, and the tone loses nothing.
constexpr double kShape = 6;

double bessel(double x) {                                   // I0, by its series
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
    return sum;
}
}  // namespace

Kernel::Kernel() {
    table_[0] = 1;
    for (int i = 1; i < kReach * kSteps; ++i) {
        if (i % kSteps == 0) continue;                      // the other samples: exactly nothing
        const double x = double(i) / kSteps, w = x / kReach;
        table_[size_t(i)] = float(std::sin(kPi * x) / (kPi * x) * bessel(kShape * std::sqrt(1 - w * w)) / bessel(kShape));
    }
}

const Kernel& Kernel::get() {
    static const Kernel kernel;
    return kernel;
}

}  // namespace nue::legacy::host_sound
