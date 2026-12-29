// Whether the console's clock goes at the pace of the world. It does when somebody plays; a test, or a guest whose clock only moves with its work, runs through minutes in a
// moment, and its sound is for nobody's ears.
#pragma once
#include <cstdint>

namespace nue::legacy::dol::audio {

class Pace {
public:
    static constexpr uint64_t kWindow = 50000000;                   // nanoseconds of the host between two judgements

    // Both times may begin anywhere. `ticks` of `rate` a second.
    bool real(uint64_t ticks, uint64_t rate, uint64_t host_ns) {
        if (!begun_) {
            begun_ = true;
            ticks_ = ticks;
            host_ = host_ns;
        }
        const uint64_t host = host_ns - host_;
        if (host < kWindow) return real_;
        const double seconds = double(ticks - ticks_) / double(rate), speed = seconds / (double(host) * 1e-9);
        real_ = speed > 0.5 && speed < 2;
        ticks_ = ticks;
        host_ = host_ns;
        return real_;
    }
private:
    bool begun_ = false, real_ = false;                             // silent until it is known
    uint64_t ticks_ = 0, host_ = 0;
};

}  // namespace nue::legacy::dol::audio
