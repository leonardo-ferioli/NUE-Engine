// The audio memory of the GameCube, and the DMA between it and main memory (0x0C005012 to 0x0C00502A).
//
// The 16 MiB have room for an expansion behind them, up to 64 MiB, where the addresses begin again. Nobody made one: what is written there is gone, and zeros come back, which
// is how the SDK's ARInit finds out that the console has 16 MiB. The Wii has no audio memory; the DMA is still there and reaches its second memory instead.
#pragma once
#include "nue_legacy/dol/audio/audio.hpp"

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace nue::legacy::dol::audio {

class AudioMemory final : public AudioRam {
public:
    static constexpr uint32_t kBytes = 16u << 20;
    std::span<uint8_t> bytes() override { return bytes_; }
private:
    std::vector<uint8_t> bytes_ = std::vector<uint8_t>(kBytes);
};

class AramDma {
public:
    // `ram`: empty on the Wii. `done`: the transfer is over.
    AramDma(Machine& machine, std::span<uint8_t> ram, std::function<void()> done);
    ~AramDma();
    AramDma(const AramDma&) = delete;
    AramDma& operator=(const AramDma&) = delete;

    // Offsets from 0x0C005000, 16 bits each. The lower half of the count starts the transfer.
    static bool mine(uint32_t offset);
    uint16_t read(uint32_t offset) const;
    void write(uint32_t offset, uint16_t value);
    bool busy() const { return pending_ != 0; }

private:
    void start();
    void copy(uint32_t main, uint32_t aram, uint32_t bytes, bool to_main);
    Machine& machine_;
    const std::span<uint8_t> ram_;
    const std::function<void()> done_;
    uint32_t main_ = 0, aram_ = 0, count_ = 0;                      // bit 31 of the count: from audio memory
    uint16_t size_ = 0, refresh_ = 156;                             // megahertz, as the boot ROM sets it
    uint32_t pending_ = 0;
    uint64_t free_at_ = 0;                                          // when the transfers that were begun are over
    std::vector<Clock::Event> events_;
    bool told_ = false;
};

}  // namespace nue::legacy::dol::audio
