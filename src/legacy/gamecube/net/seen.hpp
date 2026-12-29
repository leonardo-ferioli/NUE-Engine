// What was already said in the log: every strange thing is told once, not for each frame.
#pragma once
#include "nue/core.h"

#include <cstdint>
#include <set>

namespace nue::legacy::gamecube {

class Seen {
public:
    bool first(uint32_t what) { return seen_.size() < 256 && seen_.insert(what).second; }
private:
    std::set<uint32_t> seen_;
};

}  // namespace nue::legacy::gamecube

#define GAMECUBE_NET_LOG(level, ...) nue_log_write(level, "gamecube_net", nullptr, 0, __VA_ARGS__)
