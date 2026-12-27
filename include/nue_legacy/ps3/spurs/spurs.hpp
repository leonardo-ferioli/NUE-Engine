// SPURS, the job system of the console's firmware (libsre), written for NUE: the libraries cellSpurs and cellSync, and a kernel on the host that runs the game's
// tasks and jobs on workers of ps3/spu. A port that recompiles its own copy of the firmware module leaves this out and loads that one.
#pragma once
#include "nue_legacy/ps3/spu/spu.hpp"

#include <memory>

namespace nue::legacy::ps3 {

class Spurs {
public:
    static std::unique_ptr<Spurs> create(Runtime& runtime, Spus& spus);      // adds cellSpurs, cellSpursJq, cellSync, cellSync2
    virtual ~Spurs() = default;
};

}  // namespace nue::legacy::ps3
