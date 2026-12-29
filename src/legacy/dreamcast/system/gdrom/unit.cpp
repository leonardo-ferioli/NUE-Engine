#include "unit.hpp"

#include "layout.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast::system::gdrom {

namespace {
uint64_t microseconds(const GdDriveSettings& s, uint32_t us) { return s.instant ? 0 : uint64_t(us) * (kClock / 1000000); }
uint64_t sector_time(const GdDriveSettings& s) { return s.instant || !s.rate ? 0 : uint64_t(kUser) * kClock / s.rate; }
}  // namespace

Unit::Unit(machine::Bus& bus, const GdDriveSettings& settings)
    : bus_(bus), settings_(settings), ahead_(sector_time(settings), microseconds(settings, settings.seek_microseconds), settings.buffer / kUser), audio_(bus, settings.sound_slack) {}

// ---------------------------------------------------------------------------------------------------- disc and lid
void Unit::put(GdDisc* disc, bool changed) {
    ++discs_;
    open_ = still_ = false;
    reading_ = scan_.on = false;
    disc_ = disc;
    type_ = disc ? type_of(*disc) : uint8_t(0);
    changed_ = changed;
    head_ = kFirst;
    ahead_.leave();
    audio_.stop();
    turns_at_ = disc && changed ? bus_.now() + microseconds(settings_, settings_.spin_up_microseconds) : 0;
}

void Unit::open_lid() {
    put(nullptr, true);
    open_ = true;
}

void Unit::ask_to_open() { if (on_open_request) on_open_request(); }

void Unit::reset() {
    audio_.stop();
    scan_.on = reading_ = false;
    ahead_.leave();
    mode = {};
    head_ = kFirst;
}

Sense Unit::check() {
    if (!disc()) return sense::kNoDisc;
    if (!changed_) return sense::kGood;
    changed_ = false;
    return sense::kChanged;
}

GdDriveState Unit::state() {
    look();
    if (open_) return GdDriveState::open;
    if (!disc_) return GdDriveState::empty;
    if (bus_.now() < turns_at_) return GdDriveState::busy;
    if (scan_.on) return GdDriveState::scanning;
    if (reading_ || audio_.state() == Audio::State::playing) return GdDriveState::playing;
    return still_ ? GdDriveState::standby : GdDriveState::paused;
}

uint32_t Unit::fad() {
    look();
    if (scan_.on) return scan_place();
    return audio_.has_place() ? audio_.fad() : head_;
}

void Unit::wake() {
    if (!still_) return;
    still_ = false;
    turns_at_ = bus_.now() + microseconds(settings_, settings_.spin_up_microseconds);
}

// ---------------------------------------------------------------------------------------------------- reading
Sense Unit::begin_read(uint32_t fad, uint32_t count, const Form& form) {
    if (!disc()) return sense::kNoDisc;
    const GdTrack* track = track_at(*disc(), fad);
    if (!track) return sense::kBeyond;
    if (form.cooked && gdrom::audio(*track)) return sense::kOtherKind;
    end_scan();
    audio_.stop();
    wake();
    ahead_.ask(fad, count, std::max(bus_.now(), turns_at_));
    head_ = fad;
    reading_ = true;
    return sense::kGood;
}

Sense Unit::read_sector(uint32_t fad, const Form& form, uint8_t* out) {
    if (!disc()) return sense::kNoDisc;
    if (changed_) return sense::kChanged;
    const GdTrack* track = track_at(*disc(), fad);
    if (!track) return sense::kBeyond;
    if (form.cooked) {
        if (gdrom::audio(*track)) return sense::kOtherKind;
        if (!disc_->read_data(fad, out)) return sense::kUnreadable;
    } else {
        uint8_t whole[kWhole];
        if (!disc_->read_raw(fad, whole)) return sense::kUnreadable;
        std::memcpy(out, whole + form.offset, form.bytes);
    }
    head_ = fad;
    return sense::kGood;
}

void Unit::end_read(uint32_t next) {
    if (!reading_) return;
    reading_ = false;
    ahead_.end_at(next);
}

// ---------------------------------------------------------------------------------------------------- music
void Unit::samples(int16_t* stereo, uint32_t frames) { audio_.samples(disc(), stereo, frames); }

Sense Unit::play(uint32_t first, uint32_t end, uint32_t repeats) {
    if (!disc()) return sense::kNoDisc;
    const GdTrack* track = track_at(*disc(), first);
    if (!track || end <= first || !track_at(*disc(), end - 1)) return sense::kBeyond;
    if (!gdrom::audio(*track)) return sense::kOtherKind;
    scan_.on = false;
    wake();
    ahead_.leave();
    audio_.play(first, end, repeats, std::max(bus_.now(), turns_at_));
    return sense::kGood;
}

Sense Unit::play_tracks(uint32_t first, uint32_t last, uint32_t repeats) {
    if (!disc()) return sense::kNoDisc;
    if (first > last) return sense::kBadField;
    for (uint32_t number = first; number <= last; ++number) {
        const GdTrack* t = track_numbered(*disc(), number);
        if (!t) return sense::kBeyond;
        if (!gdrom::audio(*t)) return sense::kOtherKind;
    }
    return play(track_numbered(*disc(), first)->first, track_numbered(*disc(), last)->end, repeats);
}

void Unit::pause() {
    end_scan();
    audio_.pause();
}

void Unit::go_on() {
    end_scan();
    audio_.go_on();
}

void Unit::stop() {
    scan_.on = false;
    audio_.stop();
    ahead_.leave();
    head_ = kFirst;
    still_ = disc() != nullptr;
}

Sense Unit::seek(uint32_t fad) {
    if (!disc()) return sense::kNoDisc;
    if (!track_at(*disc(), fad)) return sense::kBeyond;
    scan_.on = false;
    wake();
    ahead_.leave();
    if (!audio_.move(fad)) audio_.stop();
    head_ = fad;
    return sense::kGood;
}

uint8_t Unit::audio_code() {
    look();
    switch (audio_.state()) {
        case Audio::State::playing: return 0x11;
        case Audio::State::paused: return 0x12;
        case Audio::State::ended: return 0x13;
        case Audio::State::failed: return 0x14;
        case Audio::State::none: break;
    }
    return 0x15;
}

// ---------------------------------------------------------------------------------------------------- scanning
Sense Unit::scan(bool backwards, uint32_t speed) {
    if (!disc()) return sense::kNoDisc;
    const auto& tracks = disc()->tracks();
    if (tracks.empty()) return sense::kBeyond;
    const uint32_t from = fad();
    end_scan();
    wake();
    ahead_.leave();
    audio_.pause();
    const bool music = audio_.has_place();
    const uint32_t begin = music ? audio_.first() : tracks.front().first, end = music ? audio_.end() : disc()->lead_out(true);
    scan_ = {true, backwards, std::max(speed ? speed : settings_.scan_speed, 1u), from, backwards ? std::min(begin, from) : std::max(end, from + 1) - 1, bus_.now()};
    return sense::kGood;
}

uint32_t Unit::scan_place(bool* over) const {
    const uint64_t moved = (bus_.now() - scan_.since) * kSectorsASecond / kClock * scan_.speed, way = scan_.backwards ? scan_.from - scan_.limit : scan_.limit - scan_.from;
    if (over) *over = moved >= way;
    const uint32_t steps = uint32_t(std::min(moved, way));
    return scan_.backwards ? scan_.from - steps : scan_.from + steps;
}

void Unit::end_scan() {
    if (!scan_.on) return;
    const uint32_t place = scan_place();
    scan_.on = false;
    if (!audio_.move(place)) head_ = place;
}

void Unit::look() {
    if (!scan_.on) return;
    bool over = false;
    scan_place(&over);
    if (over) end_scan();
}

}  // namespace nue::legacy::dreamcast::system::gdrom
