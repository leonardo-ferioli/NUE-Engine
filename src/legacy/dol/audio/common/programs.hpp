// The small programs: each is there for one thing and gone after it.
#pragma once
#include "nue_legacy/dol/audio/audio.hpp"

#include <memory>
#include <span>

namespace nue::legacy::dol::audio {

// Mails of the SDK's task protocol, from the DSP.
inline constexpr uint32_t kTaskReady = 0xDCD10000, kTaskResumed = 0xDCD10001, kTaskYields = 0xDCD10002, kTaskDone = 0xDCD10003;

std::unique_ptr<DspProgram> make_boot_stub(std::span<const uint8_t> code, DspPort port);
std::unique_ptr<DspProgram> make_card_unlock(std::span<const uint8_t> code, DspPort port);
std::unique_ptr<DspProgram> make_gba_handshake(std::span<const uint8_t> code, DspPort port);
std::unique_ptr<DspProgram> make_silent(DspPort port);              // for a program that nobody knows: it says that it is there, and nothing after that

}  // namespace nue::legacy::dol::audio
