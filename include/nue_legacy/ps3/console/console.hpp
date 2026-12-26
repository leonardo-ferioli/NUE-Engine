// A PlayStation 3 put together: every module of src/legacy/ps3 around one process. What a port's main() starts from, and what the tests from end to end use.
#pragma once
#include "nue_legacy/ps3/audio/audio.hpp"
#include "nue_legacy/ps3/gfx/gfx.hpp"
#include "nue_legacy/ps3/input/input.hpp"
#include "nue_legacy/ps3/net/net.hpp"
#include "nue_legacy/ps3/spurs/spurs.hpp"
#include "nue_legacy/ps3/system/system.hpp"

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::ps3 {

struct Code { const Executable* executable; const ppc::PPCModule* code; };
struct ConsoleDesc {
    Code program;                                       // the game's EBOOT, parsed, and its recompiled code
    std::vector<Code> modules;                          // its PRX, at the bases they were recompiled for. Loaded when the game asks for them by path
    std::vector<std::string> module_paths;              // of each of those: "/dev_bdvd/PS3_GAME/USRDIR/..."
    std::vector<const cell_spu::SPUImage*> spu_images;
    Runtime::Desc runtime;
    SystemDesc system;
    GfxDesc gfx;
    AudioDesc audio;
    NetDesc net;
    PadSource* pads = nullptr;                          // null: NUE's gamepads
    bool own_spurs = true;                              // false: the port loads the firmware's module that it recompiled itself
};
class Console {
public:
    static std::unique_ptr<Console> create(const ConsoleDesc& desc, std::string* error);
    virtual ~Console() = default;
    virtual Runtime& runtime() = 0;
    virtual System& system() = 0;
    virtual Gfx& gfx() = 0;
    virtual int run(std::span<const std::string> arguments) = 0;        // the process, until it ends. Its exit code
};

}  // namespace nue::legacy::ps3
