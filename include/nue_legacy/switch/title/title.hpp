// A Switch title with everything it needs: what a port calls.
#pragma once
#include "nue_legacy/switch/audio/renderer.hpp"
#include "nue_legacy/switch/gfx/nvn.hpp"
#include "nue_legacy/switch/input/pads.hpp"
#include "nue_legacy/switch/movie/movie.hpp"
#include "nue_legacy/switch/net/network.hpp"
#include "nue_legacy/switch/system/system.hpp"

namespace nue::legacy::nx {

struct TitleConfig {
    SystemConfig system;
    NvnConfig graphics;
    AudioOutput* audio = nullptr;               // null: NUE's mixer
    OpusFactory opus;
    MakeFilmDecoder films;                      // empty: H.264 through nue_legacy/host_video, black pictures for the rest
    InputSource* input = nullptr;               // null: NUE's input
    Reach reach = Reach::Nothing;
    std::vector<HostSymbol> symbols;            // of the port: they win over the layer's
};
class Title {
public:
    static std::unique_ptr<Title> create(const TitleConfig& config, std::span<const arm::A64Module* const> modules, std::string* error);
    virtual ~Title() = default;
    virtual bool start(std::string* error) = 0;
    virtual bool update() = 0;                  // once a frame, on the thread of the window: input, the vertical blank. False: the title ended
    virtual Host& host() = 0;
    virtual System& system() = 0;
};

}  // namespace nue::legacy::nx
