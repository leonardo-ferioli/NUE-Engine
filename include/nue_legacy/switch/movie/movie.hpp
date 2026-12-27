// Films of a Switch title. The SDK's class movie::Decoder feeds the console's video hardware; here its functions are the host's, by symbol, over the decoder that a port
// plugs into nue_legacy/host_video/decoder.hpp. Without one the pictures are black, of the right size and at the right times, so that a title goes on after its film.
#pragma once
#include "nue_legacy/host_video/decoder.hpp"

namespace nue::legacy::nx {

class Host;

// H.264 comes from host_video. The codecs that it does not name, VP8, VP9 and H.265, can be given here; null or an answer of null: black pictures.
enum class FilmCodec : uint32_t { Avc, Vp8, Vp9, Hevc };
using MakeFilmDecoder = std::function<std::unique_ptr<host_video::Decoder>(FilmCodec codec)>;

// Before System::create(). A title that brings its own decoder in software does not come here.
void add_movie(Host& host, MakeFilmDecoder make = {});

}  // namespace nue::legacy::nx
