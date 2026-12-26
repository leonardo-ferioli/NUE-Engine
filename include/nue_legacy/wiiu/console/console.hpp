// A Wii U put together: every module of src/legacy/wiiu around one process. What a port's main() starts from, and what the tests from end to end use.
#pragma once
#include "nue_legacy/wiiu/audio/audio.hpp"
#include "nue_legacy/wiiu/gfx/gfx.hpp"
#include "nue_legacy/wiiu/input/input.hpp"
#include "nue_legacy/wiiu/net/net.hpp"
#include "nue_legacy/wiiu/system/system.hpp"

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::wiiu {

struct Code { const Module* module; const ppc::PPCModule* code; };
struct ConsoleDesc {
    std::vector<Code> modules;                          // the game's libraries, then its program
    Runtime::Desc runtime;
    SystemDesc system;
    GfxDesc gfx;
    AudioDesc audio;
    NetDesc net;
    PadSource* pads = nullptr;                          // null: NUE's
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

}  // namespace nue::legacy::wiiu
