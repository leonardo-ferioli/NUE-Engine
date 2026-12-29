#pragma once
#include "nue_legacy/atrac/atrac.hpp"
#include <memory>

namespace nue::legacy::atrac::plus {
bool supports(uint32_t channels);                       // 1 to 8 without 5
std::unique_ptr<Decoder> make_decoder(const Stream& stream);
}  // namespace nue::legacy::atrac::plus
