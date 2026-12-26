// Which decoders there are (codec.hpp). Package ps4-audio-codecs.
#include "codecs/codec.hpp"

namespace nue::legacy::ps4::audio {

std::unique_ptr<Decoder> create_decoder(Codec, std::span<const uint8_t>) { return nullptr; }

}  // namespace nue::legacy::ps4::audio
