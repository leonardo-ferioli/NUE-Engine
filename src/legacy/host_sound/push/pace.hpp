// Keeps the ring at its wanted length by the speed at which it is played: a controller with a proportional and an integral part, half a percent either way at most.
//
// The ring's length jumps with every push and every request, so what is looked at is its average over some hundred milliseconds. A deviation of 40 % of the wanted length is
// taken back at full speed. The integral part learns how far the two clocks are apart; both together are damped critically: with a ring of 40 ms and a console that is
// 0.3 % too fast the ring grows by 8 ms in the first 7 seconds, is back within 1 ms after 25, and stays there. Everything goes with the wanted length: half the ring, half the time.
#pragma once

namespace nue::legacy::host_sound {

class Pace {
public:
    static constexpr double kMost = 0.005;
    // Seconds of sound in the ring, those that should be there, and how long the answer will be used. Returns the speed.
    double next(double waiting, double wanted, double elapsed);
    void restart() { started_ = false; }                    // the ring was filled or cut: only what is known of the clocks still counts
    double speed() const { return speed_; }
private:
    bool started_ = false;
    double average_ = 0, clocks_ = 0, speed_ = 1;
};

}  // namespace nue::legacy::host_sound
