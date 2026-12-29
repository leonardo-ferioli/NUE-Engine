#include "packets.hpp"

#include "layout.hpp"
#include "nue/core.h"
#include "security.hpp"
#include "subcode.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast::system::gdrom {

namespace {

uint32_t three(const uint8_t* p) { return uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2]; }
uint32_t place(const uint8_t* p, bool msf) { return msf ? to_fad(p[0], p[1], p[2]) : three(p); }
uint32_t two(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }

constexpr char kMaker[] = "SE      ", kSystem[] = "Rev 6.43", kDate[] = "990408";

}  // namespace

void Packets::reset() {
    last = {};
    mode_offset_ = 0;
}

Answer Packets::gives(const uint8_t* bytes, uint32_t have, uint32_t offset, uint32_t wanted) {
    Answer a;
    if (offset >= have || !wanted) return a;
    a.kind = Answer::Kind::gives;
    a.bytes.assign(bytes + offset, bytes + offset + std::min(wanted, have - offset));
    return a;
}

void Packets::mode_bytes(uint8_t out[32]) const {
    std::memset(out, 0, 32);
    const Mode& m = unit_.mode;
    out[2] = m.speed;
    out[4] = uint8_t(m.standby >> 8);
    out[5] = uint8_t(m.standby);
    out[6] = m.flags;
    out[9] = m.retries;
    std::memcpy(out + 10, kMaker, 8);
    std::memcpy(out + 18, kSystem, 8);
    std::memcpy(out + 26, kDate, 6);
}

Sense Packets::took(const std::vector<uint8_t>& bytes) {
    uint8_t now[32];
    mode_bytes(now);
    for (uint32_t i = 0; i < bytes.size() && mode_offset_ + i < 10; ++i) now[mode_offset_ + i] = bytes[i];
    unit_.mode = {now[2], uint16_t(two(now + 4)), now[6], now[9]};
    return {};
}

Answer Packets::status(const uint8_t* p) {
    const uint32_t fad = unit_.fad();
    const GdTrack* t = unit_.disc() ? track_at(*unit_.disc(), fad) : nullptr;
    const uint32_t repeats = unit_.audio().has_place() ? unit_.audio().repeats() : 0;
    const uint8_t all[10] = {uint8_t(unit_.state()), uint8_t(unit_.type() | (repeats & 15)), uint8_t(t ? t->control << 4 | 1 : 0), uint8_t(t ? t->number : 0), 1, uint8_t(fad >> 16), uint8_t(fad >> 8), uint8_t(fad), 0, 0};
    return gives(all, sizeof all, p[2], p[4]);
}

Answer Packets::play(const uint8_t* p) {
    const unsigned kind = p[1] & 7;
    if (kind == 7) {
        unit_.go_on();
        return done({});
    }
    if (kind != 1 && kind != 2) return done(sense::kBadField);
    const uint32_t first = place(p + 2, kind == 2);
    uint32_t end = place(p + 8, kind == 2);
    if (!end && unit_.disc()) {                                    // to the end of the area
        const GdTrack* t = track_at(*unit_.disc(), first);
        end = unit_.disc()->lead_out(t && t->high_density);
    }
    return done(unit_.play(first, end, p[6] & 15));
}

Answer Packets::seek(const uint8_t* p) {
    switch (p[1] & 15) {
        case 1: return done(unit_.seek(three(p + 2)));
        case 2: return done(unit_.seek(place(p + 2, true)));
        case 3: unit_.stop(); return done({});
        case 4: unit_.pause(); return done({});
        default: return done(sense::kBadField);
    }
}

bool form_of(const uint8_t sector[kWhole], bool audio, unsigned expected, unsigned parts, Form* form, Sense* why) {
    enum : unsigned { kOther = 1, kData = 2, kSubheader = 4, kHeader = 8 };
    const bool two = !audio && sector[15] == 2, second_form = two && (sector[18] & 0x20);
    const unsigned kind = audio ? 1 : !two ? 2 : 3;                // music, mode 1, mode 2; then 4 and 5: the forms of mode 2, 6: mode 2 without forms
    const bool right = expected == 0 || expected == kind || (two && (expected == 6 || expected == (second_form ? 5u : 4u)));
    if (!right) { *why = sense::kOtherKind; return false; }
    *why = sense::kBadField;
    if (audio) {
        if (!(parts & kData)) return false;
        *form = {0, uint16_t(kWhole), false};
        return true;
    }
    if (parts == (kOther | kData | kSubheader | kHeader)) {
        *form = {0, uint16_t(kWhole), false};
        return true;
    }
    if (parts & kOther) return false;                              // what checks and corrects a sector alone
    if (parts == kData && expected != 6) {
        *form = second_form ? Form{24, 2324, false} : kFile;
        return true;
    }
    if (!two) parts &= ~unsigned(kSubheader);                      // mode 1 has none
    struct Part { unsigned bit, begin, end; };
    const Part of_two[] = {{kHeader, 12, 16}, {kSubheader, 16, 24}, {kData, expected == 6 ? 16u : 24u, expected == 6 ? kWhole : second_form ? 2348u : 2072u}}, of_one[] = {{kHeader, 12, 16}, {kData, 16, 2064}, {0, 0, 0}};
    unsigned begin = 0, end = 0;
    for (const Part& part : two ? of_two : of_one) {
        if (!part.bit || !(parts & part.bit)) continue;
        if (end && part.begin > end) return false;                 // the subheader is in between
        if (!end) begin = part.begin;
        end = part.end;
    }
    if (!end) return false;
    *form = {uint16_t(begin), uint16_t(end - begin), false};
    return true;
}

Answer Packets::read(const uint8_t* p, bool second) {
    Answer a;
    a.fad = place(p + 2, p[1] & 1);
    a.count = second ? two(p + 6) : three(p + 8);                  // the second kind also names what will be read next, which changes nothing here
    if (!a.count) return done({});
    const GdTrack* t = track_at(*unit_.disc(), a.fad);
    if (!t) return done(sense::kBeyond);
    uint8_t sector[kWhole] = {};
    if (!audio(*t) && !unit_.disc()->read_raw(a.fad, sector)) return done(sense::kUnreadable);
    Sense why;
    if (!form_of(sector, audio(*t), p[1] >> 1 & 7, p[1] >> 4, &a.form, &why)) return done(why);
    a.kind = Answer::Kind::reads;
    return a;
}

Answer Packets::run(const uint8_t p[kPacketBytes]) {
    const uint8_t command = p[0];
    switch (command) {
        case 0x10: return status(p);
        case 0x11: {
            uint8_t all[32];
            mode_bytes(all);
            return gives(all, sizeof all, p[2], p[4]);
        }
        case 0x12: {
            Answer a;
            mode_offset_ = p[2];
            a.wants = mode_offset_ < 10 ? std::min<uint32_t>(p[4], 10 - mode_offset_) : 0;
            if (a.wants) a.kind = Answer::Kind::takes;
            return a;
        }
        case 0x13: {
            const uint8_t all[10] = {0xF0, 0, last.key, 0, 0, 0, 0, 0, last.code, last.qualifier};
            last = {};
            return gives(all, sizeof all, 0, p[4]);
        }
        case 0x16: unit_.ask_to_open(); return done({});
        case 0x72: return done({});                                // with a byte of the console's number, before 73
        case 0x73: {
            Answer a;
            a.kind = Answer::Kind::gives;
            a.bytes = command_list();
            return a;
        }
        case 0x00: case 0x14: case 0x15: case 0x20: case 0x21: case 0x22: case 0x30: case 0x31: case 0x40: case 0x70: case 0x71: break;
        default:
            if (!(complained_[command >> 5] >> (command & 31) & 1)) {
                complained_[command >> 5] |= 1u << (command & 31);
                nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "disc drive: packet command %02X is not known: the program is told so", command);
            }
            return done(sense::kUnknownCommand);
    }
    if (const Sense s = unit_.check(); !s.good()) return done(s);
    switch (command) {
        case 0x14: {
            uint32_t words[kTocWords];
            uint8_t all[4 * kTocWords];
            if (!toc(*unit_.disc(), p[1] & 1, words)) return done(sense::kBadField);
            for (uint32_t i = 0; i < kTocWords; ++i) for (unsigned k = 0; k < 4; ++k) all[4 * i + k] = uint8_t(words[i] >> (24 - 8 * k));
            return gives(all, sizeof all, 0, two(p + 3));
        }
        case 0x15: {
            const Session s = session(*unit_.disc(), p[2]);
            const uint8_t all[6] = {uint8_t(unit_.state()), 0, s.first, uint8_t(s.fad >> 16), uint8_t(s.fad >> 8), uint8_t(s.fad)};
            return gives(all, sizeof all, 0, p[4]);
        }
        case 0x20: return play(p);
        case 0x21: return seek(p);
        case 0x22: return done(unit_.scan(p[2] & 1, p[3]));
        case 0x30: return read(p, false);
        case 0x31: return read(p, true);
        case 0x40: {
            uint8_t all[kSubcodeBytes];
            const uint32_t have = subcode(unit_, p[1] & 15, all);
            return have ? gives(all, have, 0, two(p + 3)) : done(sense::kBadField);
        }
        case 0x71: {
            Answer a;
            a.kind = Answer::Kind::gives;
            a.bytes = security_reply(*unit_.disc());
            return a;
        }
        default: return done({});                                  // 00: is it ready; 70: read the ring between both areas
    }
}

void identify(uint8_t out[80]) {
    std::memset(out, 0, 80);
    const auto text = [out](uint32_t at, uint32_t room, const char* words) {
        std::memset(out + at, ' ', room);
        std::memcpy(out + at, words, std::min<size_t>(std::strlen(words), room));
    };
    text(0x10, 16, "SE");
    text(0x20, 16, "CD-ROM DRIVE");
    text(0x30, 16, "6.43");
}

}  // namespace nue::legacy::dreamcast::system::gdrom
