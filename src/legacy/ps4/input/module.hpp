// The parts of the input layer.   pad/: libScePad, libScePadTracker, libSceMove (not connected)      desktop/: libSceMouse, libSceKeyboard, libSceDbgKeyboard
#pragma once
#include "nue_legacy/ps4/bridge/errors.hpp"
#include "nue_legacy/ps4/bridge/library.hpp"
#include "nue_legacy/ps4/bridge/services.hpp"
#include "nue_legacy/ps4/input/input.hpp"

namespace nue::legacy::ps4::input {

const InputConfig& configuration();
void add_pad();                            // pad/exports.cpp
void add_desktop();                        // desktop/exports.cpp

}  // namespace nue::legacy::ps4::input
