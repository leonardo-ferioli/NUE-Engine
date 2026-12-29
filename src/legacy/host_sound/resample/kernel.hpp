// The curve between the samples: a sinc under Kaiser's window, 16 samples to each side. As a table that is read with straight lines between its entries, which are 1/256 of a
// sample apart: the error of that is below -100 dB.
#pragma once
#include <array>
#include <cstdint>

namespace nue::legacy::host_sound {

class Kernel {
public:
    static constexpr int kReach = 16, kSteps = 256;
    static const Kernel& get();                             // made at the first call: before a voice plays, not on its thread
    float at(float distance) const {                        // 0 to kReach
        const float place = distance * kSteps;
        const auto i = uint32_t(place);
        if (i > uint32_t(kReach * kSteps)) return 0;
        return table_[i] + (table_[i + 1] - table_[i]) * (place - float(i));
    }
private:
    Kernel();
    std::array<float, kReach * kSteps + 2> table_{};
};

}  // namespace nue::legacy::host_sound
