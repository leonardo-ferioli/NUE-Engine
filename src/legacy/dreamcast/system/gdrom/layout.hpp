// What is where on a disc, in the words of the drive: the table of contents of an area, sessions, the track that has a sector, the type.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <cstdint>

namespace nue::legacy::dreamcast::system::gdrom {

inline constexpr unsigned kTocWords = 102;                         // 99 tracks, the first one, the last one, the end

const GdTrack* track_at(const GdDisc& disc, uint32_t fad);         // a pause belongs to the track before it. Null before the first one and behind the last one
const GdTrack* track_numbered(const GdDisc& disc, uint32_t number);
bool audio(const GdTrack& track);

// The words as a processor sees them: control << 28 | 1 << 24 | FAD; for the first and the last track the number in bits 16 to 23. What there is not is all ones.
// Area 0 of a GD-ROM is the one that every drive reads, 1 is the other; a CD has only area 0, with all of its tracks. False: the disc has no such area.
bool toc(const GdDisc& disc, unsigned area, uint32_t words[kTocWords]);
void last_session(const GdDisc& disc, uint32_t words[kTocWords]);                               // the tracks of a CD's last session in the same form

// Number 0: how many there are, and the end of the disc. Another one: its first track, and where that begins. Without such a session both are 0 and 0xFFFFFF.
struct Session { uint8_t first = 0; uint32_t fad = 0xFFFFFF; };
Session session(const GdDisc& disc, unsigned number);

uint8_t type_of(GdDisc& disc);                                     // reads a sector of a CD to know its mode

}  // namespace nue::legacy::dreamcast::system::gdrom
