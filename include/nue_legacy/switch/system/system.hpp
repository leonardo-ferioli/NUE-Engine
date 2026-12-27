// The system side of a Switch title: the kernel under the recompiled SDK, the start of a title, files and saves, the small services.
//
//   auto host = nx::Host::create();
//   nx::add_nvn(*host, graphics); nx::add_audio(*host, ...); nx::add_input(*host, ...);        // the parts that the program wants
//   auto system = nx::System::create(*host, config, &error);
//   system->attach(main_module); system->attach(sdk_module);                                   // recompiled
//   system->start();
//   while (!system->wait(0)) pump_events();
#pragma once
#include "nue_legacy/switch/bridge/host.hpp"

namespace nue::legacy::nx {

struct User { std::array<uint64_t, 2> id{0x4E5545, 1}; std::string nickname = "NUE"; };
struct SystemConfig {
    std::string exefs, romfs, saves, cache, sd_card;                                        // folders: paths of NUE's virtual file system, or native ones
    std::vector<std::string> add_on_romfs;      // by the index of the add-on content
    bool docked = true;
    std::string language = "en-US";
    std::vector<User> users{User{}};
    std::string fonts[6];                       // standard, Chinese simplified, its extension, Chinese traditional, Korean, Nintendo's symbols. Empty: the layer's own
    uint64_t heap_bytes = 0;                    // how much memory the title is told of; 0: 3285 MiB
    size_t host_stack_factor = 4;               // recompiled frames are larger than the guest's
    bool free_running = false;                  // threads run on all of the host's processors at once instead of on three virtual cores: for tests
    std::function<uint64_t()> ticks;            // empty: the host's clock at 19.2 MHz. A test steps its own
    std::function<void(std::string_view)> output;                                           // svcOutputDebugString and lm; empty: NUE's log
};
class System {
public:
    static std::unique_ptr<System> create(Host& host, const SystemConfig& config, std::string* error);        // reads main.npdm and the modules, puts them in memory
    virtual ~System() = default;
    virtual void attach(const arm::A64Module& module) = 0;                                  // for the module with its build id, now or when nn::ro loads it
    virtual bool start(std::string* error) = 0;                                             // the main thread, on its own
    virtual bool wait(uint32_t milliseconds) = 0;                                           // true: the title ended
    virtual const std::vector<Module>& modules() const = 0;

    // What happens to the title from outside. The first three go to everybody who listens to the Host (bridge/host.hpp, Outside).
    virtual void vblank() = 0;                  // 60 times a second
    virtual void set_docked(bool docked) = 0;
    virtual void set_focused(bool focused) = 0;
    virtual void request_exit() = 0;
};

}  // namespace nue::legacy::nx
