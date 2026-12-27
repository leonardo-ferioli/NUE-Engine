// A Nintendo 3DS title with everything it needs: what a port calls.
#pragma once
#include "nue_legacy/n3ds/audio/csnd.hpp"
#include "nue_legacy/n3ds/audio/dsp.hpp"
#include "nue_legacy/n3ds/gfx/gpu.hpp"
#include "nue_legacy/n3ds/input/hid.hpp"
#include "nue_legacy/n3ds/net/sockets.hpp"
#include "nue_legacy/n3ds/system/system.hpp"

namespace nue::legacy::n3ds {

struct RunConfig {
    std::string file;                           // .3ds, .cci, .cia, .cxi, .3dsx: a path of NUE's virtual file system, or a native one
    std::string storage = "user:n3ds/";         // where saves and extra data live; empty: in memory
    d3d11x::Gpu* gpu = nullptr;                 // null: the software GPU, and no window (tests read screen_picture())
    GpuOptions graphics;
    bool sound = true;                          // through nue_legacy/host_sound: DSP and csnd added
    AacDecoder* aac = nullptr;
    HidSource* hid = nullptr;                   // null: NUE's input
    Reach reach = Reach::Nothing;
    UserProfile user;
    ProcessConfig process;
};
class RunningTitle {
public:
    // `modules`: the title's own, and one for each CRO that it loads.
    static std::unique_ptr<RunningTitle> create(const RunConfig& config, std::span<const arm::A32Module* const> modules, std::string* error);
    virtual ~RunningTitle() = default;
    virtual bool run_picture() = 0;             // false: the title ended
    virtual System& system() = 0;
    virtual GpuDevice& graphics() = 0;
};

}  // namespace nue::legacy::n3ds
