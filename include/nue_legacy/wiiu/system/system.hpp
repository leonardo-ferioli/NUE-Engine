// Cafe OS: coreinit and the libraries around it, as tables for the runtime, and the start of a program. `create` adds all of them; a port may add its own afterwards.
#pragma once
#include "nue_legacy/wiiu/bridge/runtime.hpp"

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace nue::legacy::wiiu {

struct SystemDesc {
    std::string content, save;                                   // folders of NUE's virtual file system: /vol/content and /vol/save
    TitleInfo title;
    uint32_t language = 1, region = 2 /* 1 Japan, 2 America, 4 Europe */;
    std::string account_name = "NUE";
    uint32_t persistent_id = 0x80000001;                         // names the folder of the player's saves
    std::function<void(std::string_view)> print;
};
class System {
public:
    static std::unique_ptr<System> create(Runtime& runtime, const SystemDesc& desc, std::string* error);
    virtual ~System() = default;
    virtual int run(std::span<const std::string> arguments) = 0; // the three default threads, the heaps, the program's entry on core 1. Its exit code
    virtual void request_exit() = 0;                             // the game reads it with ProcUIProcessMessages
    virtual void background(bool on) = 0;                        // the host went to the background (a phone), or came back
};

}  // namespace nue::legacy::wiiu
