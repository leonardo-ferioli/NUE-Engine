// What a frame of ATRAC3plus says, before anything is computed from it. A frame is a row of blocks, each with one channel or with a pair. A channel has 2048 lines: 16 bands of 128.
// For quantisation the lines are divided into up to 32 zones, narrow ones below and wide ones above.
#pragma once
#include "../common/bit_reader.hpp"
#include "../common/gain.hpp"
#include <array>
#include <cstdint>

namespace nue::legacy::atrac::plus {

inline constexpr uint32_t kBands = 16, kBandLines = 128, kLines = kBands * kBandLines, kZones = 32, kWaves = 48, kNoiseOff = 15;
inline constexpr std::array<uint16_t, kZones + 1> kZoneEdge = {0,   16,  32,  48,  64,  80,  96,   112,  128,  160,  192,  224,  256,  288,  320,  352, 384,
                                                              448, 512, 576, 640, 704, 768, 896, 1024, 1152, 1280, 1408, 1536, 1664, 1792, 1920, 2048};
// The bands share five noise levels: band 0; 1-2; 3-5; 6-10; 11-15.
inline constexpr std::array<uint8_t, kBands> kNoiseGroup = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4};

struct Wave {                                           // a sine: 2048 steps make a circle
    uint16_t frequency = 0;                             // steps per sample of its band
    uint8_t amplitude = 0;                              // quarters of a power of two
    uint8_t phase = 0;                                  // 32 to a circle
};
struct WaveGroup {                                      // the sines of one band of one channel
    uint8_t first = 0, count = 0;                       // in Tones::wave
    bool starts = false, stops = false;                 // the frame holds the moment they set in or end
    uint8_t start = 0, stop = 32;                       // that moment, in steps of 4 samples
};
struct Tones {
    std::array<Wave, kWaves> wave{};
    std::array<bool, kBands> negated{};                 // the second channel has the band's sines upside down
};

struct Channel {
    std::array<uint8_t, kZones> word_length{};          // 0: the zone has no numbers of its own
    std::array<uint8_t, kZones> scale_factor{};
    std::array<uint8_t, kZones> table{};                // which of the code tables; for an empty zone of the second channel: 0 repeats the first channel's lines
    bool second_set = false;                            // which of the two sets of code tables
    std::array<int16_t, kLines> line{};
    std::array<uint8_t, 5> noise{};                     // kNoiseOff: none
    std::array<bool, kBands> steep{};                   // shape of the window between this frame and the next
    std::array<GainCurve, kBands> gain{};
    std::array<WaveGroup, kBands> waves{};
};
struct Block {
    uint32_t channels = 1;
    uint32_t zones = 0, used_zones = 0;                 // told, and up to the last one that has lines in either channel
    uint32_t bands = 0, coded_bands = 0;                // the bands these zones reach
    bool muted = false;                                 // no lines, though all the rest counts
    std::array<bool, kBands> swapped{}, negated{};      // the pair's lines change places; the second channel's change sign
    Tones tones;
    std::array<Channel, 2> channel{};
};

// One block, whose `channels` is set. false: the frame is damaged. Reading past the end is not noticed here: BitReader::overrun() tells.
bool read_block(BitReader& in, Block& block);

// Its parts, in the order they come. `ch` 1 is told from channel 0, the one before it.
bool read_word_lengths(BitReader& in, Block& block, uint32_t ch);
bool read_scale_factors(BitReader& in, Block& block, uint32_t ch);
bool read_code_tables(BitReader& in, Block& block, uint32_t ch, bool all_tables);
void read_spectrum(BitReader& in, Block& block, uint32_t ch, bool all_tables);
bool read_gain(BitReader& in, Block& block, uint32_t ch);
bool read_tones(BitReader& in, Block& block);
// One flag for each band: none, all, or each told. The bands from `count` on get none.
void read_band_flags(BitReader& in, std::array<bool, kBands>& flags, uint32_t count);

}  // namespace nue::legacy::atrac::plus
