// The tests of the recompiler run a second time, with the interpreter in the place of what the recompiler writes: a module whose functions all interpret themselves. guests.cmake makes
// a header <program>.h with it, which the test includes as if it were the recompiler's, and puts this file in front of every source of the test. Two names mean something else there:
//   a32_default_host()   has the interpreter as `miss`, because it can go on where no function begins, and recompiled code needs a landing for that
//   ArenaMemory          has the program's bytes in it, which recompiled code does not need and these tests therefore leave out
#pragma once
#include "nue_legacy/arm/a32/module.hpp"
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/guest_memory.hpp"

#include <memory>

namespace stand_in {

nue::legacy::arm::A32Module module(const char* name);           // of the program folder of that name in STAND_IN_FOLDER
const nue::legacy::arm::A32Host& host();

class Arena {
public:
    static std::unique_ptr<Arena> create(const nue::legacy::ArenaConfig& config);
    uint8_t* base() const { return memory_->base(); }
    nue_result commit(uint32_t address, uint32_t bytes, uint32_t protection);                       // and the code of the programs, once
private:
    std::unique_ptr<nue::legacy::ArenaMemory> memory_;
    bool loaded_ = false;
};

}  // namespace stand_in

#define a32_default_host ::stand_in::host
#define ArenaMemory ::stand_in::Arena
