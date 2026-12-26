// Nothing yet: package atrac puts its own code in this file's place. Who asks for a decoder before that gets none, with the reason.
#include "nue_legacy/atrac/atrac.hpp"

namespace nue::legacy::atrac {
namespace {
bool not_yet(std::string* error) {
    if (error) *error = "atrac: the decoder is not written yet";
    return false;
}
}  // namespace
std::unique_ptr<Decoder> Decoder::create(const Stream&, std::string* error) { not_yet(error); return nullptr; }
bool parse_at3(std::span<const uint8_t>, File&, std::string* error) { return not_yet(error); }
bool parse_parameters(uint16_t, Stream&) { return false; }
}  // namespace nue::legacy::atrac
