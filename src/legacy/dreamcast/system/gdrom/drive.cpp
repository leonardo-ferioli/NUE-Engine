// The drive as the console knows it: the mechanism and its registers put together.
#include "nue_legacy/dreamcast/system/gdrom.hpp"

#include "layout.hpp"
#include "task_file.hpp"
#include "unit.hpp"

#include <utility>

namespace nue::legacy::dreamcast::system {

struct GdDrive::Parts {
    Parts(machine::Bus& bus, const GdDriveSettings& settings) : unit(bus, settings), registers(unit) {}
    gdrom::Unit unit;
    gdrom::TaskFile registers;
};

GdDrive::GdDrive(machine::Bus& bus, const GdDriveSettings& settings) : parts_(std::make_unique<Parts>(bus, settings)) {}
GdDrive::~GdDrive() = default;

void GdDrive::set_disc(GdDisc* disc) { parts_->unit.put(disc, false); }
GdDisc* GdDrive::disc() const { return parts_->unit.disc(); }
void GdDrive::open_lid() { parts_->unit.open_lid(); }
void GdDrive::close_lid(GdDisc* disc) { parts_->unit.put(disc, true); }
void GdDrive::on_open_request(std::function<void()> action) { parts_->unit.on_open_request = std::move(action); }

GdDriveStatus GdDrive::status() const {
    gdrom::Unit& unit = parts_->unit;
    GdDriveStatus s;
    s.state = unit.state();
    s.type = unit.type();
    s.fad = unit.fad();
    const GdTrack* track = unit.disc() ? gdrom::track_at(*unit.disc(), s.fad) : nullptr;
    s.track = track ? track->number : uint8_t(0);
    s.repeats = uint8_t(unit.audio().has_place() ? unit.audio().repeats() : 0);
    return s;
}

void GdDrive::reset() {
    parts_->registers.reset();
    parts_->unit.reset();
}

void GdDrive::cd_samples(int16_t* stereo, uint32_t frames) { parts_->unit.samples(stereo, frames); }
uint32_t GdDrive::dma_read(uint8_t* out, uint32_t bytes) { return parts_->registers.dma_read(out, bytes); }
uint64_t GdDrive::read(uint32_t address, unsigned bytes) { return parts_->registers.read(address, bytes); }
void GdDrive::write(uint32_t address, uint64_t value, unsigned bytes) { parts_->registers.write(address, uint32_t(value), bytes); }

gdrom::Unit& GdDrive::unit() { return parts_->unit; }
const GdDriveSettings& GdDrive::settings() const { return parts_->unit.settings(); }

}  // namespace nue::legacy::dreamcast::system
