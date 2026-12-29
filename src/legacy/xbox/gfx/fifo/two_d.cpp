#include "fifo/two_d.hpp"

#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

// The methods of each class that are remembered; those that act are in method() as well.
constexpr Known kSurfaceMethods[] = {{0x180, 3}, {0x300, 4}};
constexpr Known kBlitMethods[] = {{0x180, 8}, {0x2FC, 4}};
constexpr Known kRectangleMethods[] = {{0x180, 7}, {0x2FC, 3}, {0x3FC, 65}, {0x5F4, 67}};
constexpr Known kCopyMethods[] = {{0x180, 3}, {0x30C, 8}};
constexpr Known kValueMethods[] = {{0x180}, {0x300, 2}};
constexpr Known kPatternMethods[] = {{0x180}, {0x300, 8}, {0x400, 16}, {0x500, 32}, {0x600, 32}, {0x700, 64}};

}  // namespace

uint32_t pixel_bytes(uint32_t format) {
    if (format == 1) return 1;                                      // Y8
    if (format >= 2 && format <= 5) return 2;                       // X1R5G5B5 in two forms, R5G6B5, Y16
    if (format >= 6 && format <= 0xB) return 4;                     // 32 bits in five forms, Y32
    return 0;
}

void TwoD::reset() {
    registers_ = {};
    surface_source_ = surface_destination_ = copy_source_ = copy_destination_ = kNoObject;
    clipped_ = false;
}

KelvinState::Dma TwoD::memory(uint32_t instance) const { return chip_.memory_object(instance); }

void TwoD::latch_fence(uint32_t value) {
    chip_.renderer.finish();                                        // who sees the fence may look at what was drawn before it
    chip_.pgraph.set(kGraphFence, value);
}

void TwoD::method(uint32_t klass, uint32_t method, uint32_t value) {
    // The same in every class of the chip.
    if (method == kNop && klass) { if (value) chip_.software_interrupt(method, value); return; }

    const auto remember = [&](Class c, const auto& known) {
        if (!is_known(known, method)) return chip_.unknowns.method(klass, method);
        registers_[c][method / 4 % kWords] = value;
    };
    switch (klass) {
        case 0x62:
            remember(kSurfaces, kSurfaceMethods);
            if (method == 0x184) surface_source_ = chip_.find_object(value);
            if (method == 0x188) surface_destination_ = chip_.find_object(value);
            return;
        case 0x9F:
            switch (method) {
                case 0x108: return;                                 // wait for idle: everything before it is done
                case kFlipRead: case kFlipWrite: case kFlipModulo: return chip_.flip_counter(method, value);
                case kFlipIncrement: return chip_.flip_increment();
                case kFlipStall: return chip_.flip_stall();
                default: break;
            }
            remember(kBlit, kBlitMethods);
            if (method == 0x188) clipped_ = value && (chip_.fifo.direct() || chip_.find_object(value) != kNoObject);
            if (method == 0x308) image_blit();
            return;
        case 0x4A:
            remember(kRectangle, kRectangleMethods);
            if (method >= 0x400 && method < 0x500 && (method & 4)) {
                const uint32_t point = get(kRectangle, method - 4);
                solid_rectangle({int16_t(point >> 16), int16_t(point & 0xFFFF), int32_t(value >> 16), int32_t(value & 0xFFFF)}, get(kRectangle, 0x3FC));
            }
            if (method >= 0x600 && method < 0x700 && (method & 4)) {
                // Two corners, cut by the clip rectangle of this form.
                const uint32_t from = get(kRectangle, method - 4), clip0 = get(kRectangle, 0x5F4), clip1 = get(kRectangle, 0x5F8);
                const int32_t left = std::max<int32_t>(int16_t(from & 0xFFFF), int16_t(clip0 & 0xFFFF)), top = std::max<int32_t>(int16_t(from >> 16), int16_t(clip0 >> 16));
                const int32_t right = std::min<int32_t>(int16_t(value & 0xFFFF), int16_t(clip1 & 0xFFFF)), bottom = std::min<int32_t>(int16_t(value >> 16), int16_t(clip1 >> 16));
                solid_rectangle({left, top, right - left, bottom - top}, get(kRectangle, 0x5FC));
            }
            return;
        case 0x39:
            remember(kCopy, kCopyMethods);
            if (method == 0x184) copy_source_ = chip_.find_object(value);
            if (method == 0x188) copy_destination_ = chip_.find_object(value);
            if (method == 0x328) copy_memory();
            return;
        case 0x12: return remember(kBeta, kValueMethods);
        case 0x72: return remember(kBeta4, kValueMethods);
        case 0x19: return remember(kClip, kValueMethods);
        case 0x43: return remember(kRop, kValueMethods);
        case 0x44:
            if (method == 0x310) latch_fence(value);
            return remember(kPattern, kPatternMethods);
        default: return chip_.unknowns.method(klass, method);
    }
}

}  // namespace nue::legacy::xbox::gfx
