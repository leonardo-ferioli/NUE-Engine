// The reverb formula written a second time: one side at a time on tapes without an end, with divisions that round down instead of shifts, and with the filters as the textbook has them: every sample of the output
// rate, a silent one between two of the slow ones. And two sets of registers of the tests' own: a pure echo, whose distance is a sum of three registers, and a room that uses all of them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "nue_legacy/spu/reverb.hpp"

namespace spu_test {

using Register = nue::legacy::spu::ReverbRegister;

inline int64_t divided(int64_t value, int64_t by) { return value >= 0 ? value / by : -((-value + by - 1) / by); }
inline int64_t kept(int64_t value) { return value < -32768 ? -32768 : value > 32767 ? 32767 : value; }
inline int64_t ended(int64_t sum) { return kept(divided(sum, 2)); }

struct Room {
    int32_t values[unsigned(Register::count)] = {};
    int32_t& operator[](Register which) { return values[unsigned(which)]; }
    int32_t operator[](Register which) const { return values[unsigned(which)]; }
    void apply(nue::legacy::spu::Reverb& reverb) const {
        for (unsigned i = 0; i < unsigned(Register::count); ++i) reverb.set(Register(i), values[i]);
    }
};

class SecondReverb {
public:
    // `halfwords`: the length of the tape: the slow samples that will be made and the largest offset.
    SecondReverb(const Room& room, size_t halfwords) : room_(room), tape_(halfwords) {}

    void step(int left, int right, int* out_left, int* out_right) {
        in_[0].push_back(left);
        in_[1].push_back(right);
        const size_t now = in_[0].size() - 1;
        const int side = int(now % 2);
        int64_t sum = 0;
        for (size_t i = 0; i < 39 && i <= now; ++i) sum += divided(int64_t(in_[side][now - i]) * tap(i), 0x4000);
        out_[side].push_back(turn(side, ended(sum), now / 2));
        out_[1 - side].push_back(0);
        int* const results[2] = {out_left, out_right};
        for (int s = 0; s < 2; ++s) {
            sum = 0;
            for (size_t i = 0; i < 39 && i <= now; ++i) sum += divided(out_[s][now - i] * tap(i), 0x2000);
            *results[s] = int(ended(sum));
        }
    }

private:
    static int64_t tap(size_t i) {
        static constexpr int kTaps[20] = {-1, 0, 2, 0, -10, 0, 35, 0, -103, 0, 266, 0, -616, 0, 1332, 0, -2960, 0, 10246, 16384};
        return kTaps[i < 20 ? i : 38 - i];
    }
    int64_t times(int64_t value, int64_t volume) const { return divided(value * volume, 0x4000); }
    int64_t v(Register which) const { return room_[which]; }
    int64_t at(size_t place, int offset) const { return tape_[place + size_t(offset / 2)]; }
    void put(size_t place, int offset, int64_t value) { tape_[place + size_t(offset / 2)] = value; }

    int64_t turn(int side, int64_t in, size_t place) {
        const auto offset = [&](Register left, int which) { return room_.values[unsigned(left) + unsigned(which)]; };
        const int same_at = offset(Register::mLSAME, side), different_at = offset(Register::mLDIFF, side);
        const int64_t loud = times(in, side == 0 ? v(Register::vLIN) : v(Register::vRIN)), rest = (0x8000 - v(Register::vIIR)) / 2 * 2;
        const int64_t same = ended(loud + times(at(place, offset(Register::dLSAME, side)), v(Register::vWALL)));
        const int64_t different = ended(loud + times(at(place, offset(Register::dLDIFF, 1 - side)), v(Register::vWALL)));
        put(place, same_at, ended(times(same, v(Register::vIIR)) + times(at(place, same_at - 2), rest)));
        put(place, different_at, ended(times(different, v(Register::vIIR)) + times(at(place, different_at - 2), rest)));
        int64_t sum = 0;
        static constexpr Register kAt[4] = {Register::mLCOMB1, Register::mLCOMB2, Register::mLCOMB3, Register::mLCOMB4};
        static constexpr Register kVolume[4] = {Register::vCOMB1, Register::vCOMB2, Register::vCOMB3, Register::vCOMB4};
        for (int i = 0; i < 4; ++i) sum += times(at(place, offset(kAt[i], side)), v(kVolume[i]));
        const int64_t first = at(place, offset(Register::mLAPF1, side) - room_[Register::dAPF1]), second = at(place, offset(Register::mLAPF2, side) - room_[Register::dAPF2]);
        int64_t out = ended(sum + times(first, -v(Register::vAPF1)));
        put(place, offset(Register::mLAPF1, side), out);
        out = ended(times(out, v(Register::vAPF1)) + 2 * first + times(second, -v(Register::vAPF2)));
        put(place, offset(Register::mLAPF2, side), out);
        return ended(times(out, v(Register::vAPF2)) + 2 * second);
    }

    Room room_;
    std::vector<int64_t> tape_;
    std::vector<int> in_[2];
    std::vector<int64_t> out_[2];
};

constexpr uint32_t kRoomSize = 0x10000;

// One reflection, one tap, both all-pass filters without a feedback: the sound comes back once, unchanged. On its way it lies on the tape between where the reflection writes and the tap reads, and then once for
// the length of each filter; in slow samples: half of (mSAME - mCOMB1) + dAPF1 + dAPF2.
inline Room echo(int left, int right, int first, int second) {
    Room room;
    room[Register::vIIR] = 0x7FFF;
    room[Register::vCOMB1] = 0x7FFF;
    room[Register::vLIN] = 0x7FFF;
    room[Register::vRIN] = 0x7FFF;
    room[Register::dAPF1] = 2 * first;
    room[Register::dAPF2] = 2 * second;
    room[Register::mLSAME] = 0xF000;
    room[Register::mLCOMB1] = 0xF000 - 2 * left;
    room[Register::mLAPF1] = 0xC000;
    room[Register::mLAPF2] = 0xA000;
    room[Register::mRSAME] = 0x8000;
    room[Register::mRCOMB1] = 0x8000 - 2 * right;
    room[Register::mRAPF1] = 0x6000;
    room[Register::mRAPF2] = 0x4000;
    room[Register::mLDIFF] = 0x2000;                   // nothing reads what these two write before it is written over
    room[Register::mRDIFF] = 0x1000;
    return room;
}

// All 32 registers, volumes of both signs, distances of a few milliseconds so that a short test hears many rounds. The largest offset is one that is written.
inline Room small_room() {
    Room room;
    room[Register::vIIR] = 0x6D80;
    room[Register::vCOMB1] = 0x54B8;
    room[Register::vCOMB2] = -0x4130;
    room[Register::vCOMB3] = -0x7001;
    room[Register::vCOMB4] = 0x2B45;
    room[Register::vWALL] = -0x4600;
    room[Register::vAPF1] = 0x5980;
    room[Register::vAPF2] = -0x3333;
    room[Register::vLIN] = -0x8000;
    room[Register::vRIN] = 0x7000;
    room[Register::dAPF1] = 0x118;
    room[Register::dAPF2] = 0x0A8;
    room[Register::mLSAME] = 0x1B40;
    room[Register::mRSAME] = 0x1828;
    room[Register::mLCOMB1] = 0x1A08;
    room[Register::mRCOMB1] = 0x1690;
    room[Register::mLCOMB2] = 0x18F0;
    room[Register::mRCOMB2] = 0x1510;
    room[Register::dLSAME] = 0x1830;
    room[Register::dRSAME] = 0x13D8;
    room[Register::mLDIFF] = 0x13D0;
    room[Register::mRDIFF] = 0x1000;
    room[Register::mLCOMB3] = 0x1200;
    room[Register::mRCOMB3] = 0x0E88;
    room[Register::mLCOMB4] = 0x1108;
    room[Register::mRCOMB4] = 0x0D40;
    room[Register::dLDIFF] = 0x1008;
    room[Register::dRDIFF] = 0x0B10;
    room[Register::mLAPF1] = 0x0B00;
    room[Register::mRAPF1] = 0x0800;
    room[Register::mLAPF2] = 0x0500;
    room[Register::mRAPF2] = 0x0280;
    return room;
}

}  // namespace spu_test
