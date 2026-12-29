// Which decoder a stream needs. The two codecs share a name and little else: atrac3plus/ and atrac3/ are decoders of their own on what lies in common/.
#include "nue_legacy/atrac/atrac.hpp"
#include "atrac3/frame.hpp"
#include "atrac3plus/frame.hpp"

namespace nue::legacy::atrac {

std::unique_ptr<Decoder> Decoder::create(const Stream& stream, std::string* error) {
    const bool is_plus = stream.codec == Codec::Atrac3plus;
    const bool right = is_plus ? plus::supports(stream.channels) : stream.channels == 1 || stream.channels == 2;
    if (!right) {
        if (error)
            *error = std::string("atrac: ") + (is_plus ? "ATRAC3plus has streams of 1 to 8 channels without 5, not of " : "ATRAC3 has streams of 1 or 2 channels, not of ") +
                     std::to_string(stream.channels);
        return nullptr;
    }
    return is_plus ? plus::make_decoder(stream) : three::make_decoder(stream);
}

}  // namespace nue::legacy::atrac
