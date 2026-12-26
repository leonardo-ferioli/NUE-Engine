// NVN, the graphics API of the Switch, on NUE's renderer (nue_legacy/d3d11x/gpu.hpp). The device of this header knows no guest: its objects are the title's own, in the title's
// memory, which on this console is the host's. guest/ joins it to a title: nvnBootstrapLoader and the names behind it, nn::vi, nv.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"

#include <functional>
#include <memory>
#include <string>

namespace nue::legacy::nx {

class Host;

struct NvnConfig {
    d3d11x::Gpu* gpu = nullptr;                 // stays while the title runs
    uint32_t major = 55, minor = 15;            // the version that the title was built for: it refuses another
    bool read_back = true;                      // what the GPU draws into memory that the processor can read comes back after its fence
    // Compiled shaders, by the hash of their code: where a port keeps them between runs. Either may be empty.
    std::function<bool(const std::array<uint8_t, 32>& key, std::vector<std::byte>& value)> load_shader;
    std::function<void(const std::array<uint8_t, 32>& key, std::span<const std::byte> value)> store_shader;
    std::function<void(const std::string&)> log;
};
// The device, for tests and tools that call NVN's functions themselves: functions by their NVN name, as the title gets them. Null: there is none of that name.
class Nvn {
public:
    static std::unique_ptr<Nvn> create(const NvnConfig& config);
    virtual ~Nvn() = default;
    virtual void* find(const char* name) = 0;                                               // cast to the function's type (src/legacy/switch/gfx/api/nvn.hpp)
};

// nue_legacy_switch_gfx_guest: every symbol of the graphics for the title. Before System::create().
void add_nvn(Host& host, const NvnConfig& config);

}  // namespace nue::legacy::nx
