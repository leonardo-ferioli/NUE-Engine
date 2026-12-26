#include "output/output.hpp"
#include "module.hpp"

namespace nue::legacy::xone::audio {

static OpenOutput g_open = nullptr;
void set_output(OpenOutput open) { g_open = open; }

std::unique_ptr<Output> open_output(OutputFormat format, Output::Pull pull, void* user) {
    if (g_open) return g_open(format, pull, user);
    if (!settings().silent) if (auto device = open_device(format, settings().latency_ms, pull, user)) return device;
    return open_clock(format, pull, user);
}

}  // namespace nue::legacy::xone::audio
