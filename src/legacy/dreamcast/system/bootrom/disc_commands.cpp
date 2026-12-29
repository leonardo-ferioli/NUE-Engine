// The commands that are over as soon as the ROM gets to them: contents, music, state, settings.
#include "disc_services.hpp"

#include "gdrom/layout.hpp"
#include "gdrom/subcode.hpp"
#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast::system::bootrom {

using gdrom::Sense;

unsigned DiscServices::parameters_of(uint32_t command) {
    switch (command) {
        case kReadPio: case kReadDma: case kSetMode: case kStatus: return 4;
        case kPlayTracks: case kPlaySectors: case kSubcode: return 3;
        case kToc: case kToc2: case kStreamDma: case kStreamDmaEx: case kStreamPio: case kStreamPioEx: case kSession: case kScan: return 2;
        case kSeek: case kGetMode: case kVersion: return 1;
        default: return 0;
    }
}

bool DiscServices::needs_disc(uint32_t command) {
    switch (command) {
        case kCheckLicence: case kReadPio: case kReadDma: case kToc: case kToc2: case kPlayTracks: case kPlaySectors: case kRelease: case kInit: case kSeek: case kStreamDma: case kScan: case kStop: case kSubcode: case kSession:
        case kStatus: case kStreamPio: case kStreamDmaEx: case kStreamPioEx: return true;
        default: return false;
    }
}

bool DiscServices::called_gd_rom() {
    if (!settings_.gd_rom_by_description || !unit_.disc() || unit_.disc()->kind() != GdDisc::Kind::cd_rom) return false;
    if (described_ != unit_.discs()) {
        described_ = unit_.discs();
        uint8_t sector[gdrom::kUser];
        says_gd_rom_ = unit_.disc()->read_data(unit_.disc()->boot_area(), sector) && std::memcmp(sector + 0x25, "GD-ROM", 6) == 0;
    }
    return says_gd_rom_;
}

// A CD has one area. The other one is answered all the same, with nothing in it: programs ask for both.
Sense DiscServices::contents(uint32_t area, uint32_t buffer) {
    uint32_t words[gdrom::kTocWords];
    if (area > 1) return gdrom::sense::kBadField;
    if (area == 1 && called_gd_rom()) gdrom::last_session(*unit_.disc(), words);
    else gdrom::toc(*unit_.disc(), area, words);
    for (uint32_t i = 0; i < gdrom::kTocWords; ++i) put_word(buffer + 4 * i, words[i]);
    request_.moved = 4 * gdrom::kTocWords;
    return {};
}

Sense DiscServices::request_status() {
    const uint32_t fad = unit_.fad();
    const GdTrack* t = gdrom::track_at(*unit_.disc(), fad);
    const uint32_t repeats = unit_.audio().has_place() ? unit_.audio().repeats() : 0;
    // The drive gives control and address the other way round here than in the table of contents.
    const uint32_t words[4] = {uint32_t(unit_.state()) | repeats << 8, t ? t->number : 0u, 1u << 28 | uint32_t(t ? t->control & 15 : 0) << 24 | (fad & 0xFFFFFF), 1};
    for (unsigned i = 0; i < 4; ++i) if (request_.p[i]) put_word(request_.p[i], words[i]);
    request_.moved = 10;                                           // of the drive's own answer
    return {};
}

Sense DiscServices::run_short() {
    const uint32_t* p = request_.p;
    const auto repeats = [](uint32_t r) { return std::min(r, gdrom::kForEver); };                // -1 is for ever, too
    switch (request_.command) {
        case kCheckLicence: case kNop: return {};
        case kToc: case kToc2: return contents(p[0], p[1]);
        case kPlayTracks: return unit_.play_tracks(p[0], p[1], repeats(p[2]));
        case kPlaySectors: return unit_.play(p[0], p[1], repeats(p[2]));
        case kPause: unit_.pause(); return {};
        case kRelease: unit_.go_on(); return {};
        case kInit:
            unit_.reset();
            return {};
        case kAbortDma: return {};                                 // there is one request at a time, and this is it: nothing moves
        case kOpenLid: unit_.ask_to_open(); return {};
        case kSeek: return unit_.seek(p[0]);
        case kScan: return unit_.scan(p[0] != 0, p[1]);
        case kStop: unit_.stop(); return {};
        case kStatus: return request_status();
        case kGetMode: {
            const gdrom::Mode& m = unit_.mode;
            const uint32_t words[4] = {m.speed, m.standby, m.flags, m.retries};
            for (unsigned i = 0; i < 4; ++i) put_word(p[0] + 4 * i, words[i]);
            request_.moved = 10;
            return {};
        }
        case kSetMode:
            unit_.mode = {uint8_t(p[0]), uint16_t(p[1]), uint8_t(p[2]), uint8_t(p[3])};
            request_.moved = 10;
            return {};
        case kSubcode: {
            uint8_t all[gdrom::kSubcodeBytes];
            const uint32_t have = p[0] < 4 ? gdrom::subcode(unit_, p[0], all) : 0;
            if (!have) return gdrom::sense::kBadField;
            request_.moved = std::min(have, p[1]);
            put(p[2], all, request_.moved);
            return {};
        }
        case kSession: {
            if (p[0] > 99) return gdrom::sense::kBadField;
            const gdrom::Session s = gdrom::session(*unit_.disc(), p[0]);
            const uint8_t all[6] = {uint8_t(unit_.state()), 0, s.first, uint8_t(s.fad >> 16), uint8_t(s.fad >> 8), uint8_t(s.fad)};
            put(p[1], all, sizeof all);
            request_.moved = sizeof all;
            return {};
        }
        case kVersion: {
            uint8_t text[32] = {};
            const uint32_t count = uint32_t(std::min<size_t>(settings_.version.size(), 27));
            std::memcpy(text, settings_.version.data(), count);
            text[count] = 2;                                       // behind the last letter is this, and no zero
            put(p[0], text, count + 1);
            request_.moved = count + 1;
            return {};
        }
        default: break;
    }
    ++unknown_;
    const uint64_t bit = uint64_t(1) << (request_.command & 63);
    if (!(complained_ & bit))
        nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "boot ROM: %s %u of the disc services: the program is told that it failed", request_.command == kRawPacket ? "a packet of the program's own, command" : "unknown command", unsigned(request_.command));
    complained_ |= bit;
    return gdrom::sense::kUnknownCommand;
}

}  // namespace nue::legacy::dreamcast::system::bootrom
