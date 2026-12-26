// The wireless chip of the Nintendo DS. For now one that is alone in the world: a game's driver starts it, looks around and finds nobody.
#pragma once
#include "nue_legacy/nds/parts.hpp"

#include <memory>
#include <vector>

namespace nue::legacy::nds {

// The air between consoles. Frames as they are sent, without the hardware headers.
class Air {
public:
    virtual ~Air() = default;
    virtual void send(uint32_t channel, std::span<const uint8_t> frame, Cycle at) = 0;
    virtual bool receive(uint32_t channel, std::vector<uint8_t>& frame, Cycle now) = 0;
};
std::unique_ptr<Air> create_empty_air();
std::vector<std::unique_ptr<Air>> create_shared_air(uint32_t consoles);                     // several consoles in one program
std::unique_ptr<WirelessUnit> create_wireless(Air& air, bool ds_lite = true);

}  // namespace nue::legacy::nds
