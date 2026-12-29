// What is strange is said in the log, once: a game does the same thing again in every frame.
#pragma once
#include "nue/core.h"

#include <cstdint>
#include <set>

namespace nue::legacy::dol::bridge {

class Seen {
public:
    bool first(uint32_t what) { return seen_.size() < 256 && seen_.insert(what).second; }
private:
    std::set<uint32_t> seen_;
};

}  // namespace nue::legacy::dol::bridge

#define DOL_BRIDGE_LOG(level, ...) nue_log_write(level, "dol_bridge", nullptr, 0, __VA_ARGS__)
