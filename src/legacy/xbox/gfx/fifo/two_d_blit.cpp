// Rectangles of pixels: from one surface to another, or of one colour. Where the renderer has drawn they go through it; elsewhere they are copies of memory, which the
// texture cache notices as it notices the processor's own stores.
#include "fifo/two_d.hpp"

#include "device/chip.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

struct Span { uint32_t base, bytes; };
Span span(uint32_t base, uint32_t pitch, uint32_t x, uint32_t y, uint32_t row, uint32_t lines) {
    return {(base + y * pitch + x) & 0x07FFFFFF, lines ? (lines - 1) * pitch + row : 0};
}

}  // namespace

// The size is the last word of a blit, so this is where it happens.
void TwoD::image_blit() {
    const uint32_t surfaces = get(kSurfaces, 0x304), from = get(kBlit, 0x300), to = get(kBlit, 0x304), size = get(kBlit, 0x308);
    const KelvinState::Dma source = memory(surface_source_), destination = memory(surface_destination_);
    Blit b{source.base + get(kSurfaces, 0x308), surfaces & 0xFFFF, destination.base + get(kSurfaces, 0x30C), surfaces >> 16, get(kSurfaces, 0x300),
           from & 0xFFFF, from >> 16, to & 0xFFFF, to >> 16, size & 0xFFFF, size >> 16, get(kBlit, 0x2FC)};
    const uint32_t pixel = pixel_bytes(b.format);
    if (!pixel) return chip_.unknowns.once("a blit between surfaces of a format that is not known");
    if (!source.limit || !destination.limit) return chip_.unknowns.once("a blit without the memory objects of its surfaces");
    if (clipped_) {
        const uint32_t point = get(kClip, 0x300), extent = get(kClip, 0x304);
        const uint32_t left = std::max(b.to_x, point & 0xFFFF), top = std::max(b.to_y, point >> 16);
        const uint32_t right = std::min(b.to_x + b.width, (point & 0xFFFF) + (extent & 0xFFFF)), bottom = std::min(b.to_y + b.height, (point >> 16) + (extent >> 16));
        if (right <= left || bottom <= top) return;
        b.x += left - b.to_x; b.y += top - b.to_y; b.to_x = left; b.to_y = top; b.width = right - left; b.height = bottom - top;
    }
    if (!b.width || !b.height) return;
    const Span in = span(b.source, b.source_pitch, b.x * pixel, b.y, b.width * pixel, b.height), out = span(b.destination, b.destination_pitch, b.to_x * pixel, b.to_y, b.width * pixel, b.height);

    // Blending with a factor that is all or nothing is a copy or nothing.
    if (b.operation == 2) {
        const uint32_t beta = get(kBeta, 0x300), factor = beta >> 31 ? 0 : beta >> 23 & 0xFF;
        if (factor == 0) return;
        if (factor == 0xFF) b.operation = 3;
        else if (!chip_.front_end.drawn().overlaps(in.base, in.bytes) && !chip_.front_end.drawn().overlaps(out.base, out.bytes) && blend(b, factor)) return;
    }
    if (b.operation != 3) chip_.unknowns.once("a blit with operation " + std::to_string(b.operation) + " (3 copies)");

    if (chip_.front_end.drawn().overlaps(in.base, in.bytes) || chip_.front_end.drawn().overlaps(out.base, out.bytes)) {
        chip_.front_end.drawn().add(out.base, out.bytes);
        return chip_.renderer.blit(b);
    }
    if (!copy_lines(in.base, b.source_pitch, out.base, b.destination_pitch, b.width * pixel, b.height)) chip_.unknowns.once("a blit from or to memory that is not there");
}

// Of colours with 8 bits per channel, in memory. False: another format.
bool TwoD::blend(const Blit& b, uint32_t factor) {
    if (pixel_bytes(b.format) != 4 || b.format == 0xB) return false;
    const PhysicalMemory& ram = chip_.host.ram();
    std::vector<uint8_t> above(b.width * 4), below(b.width * 4);
    for (uint32_t line = 0; line < b.height; ++line) {
        const uint32_t out = b.destination + (b.to_y + line) * b.destination_pitch + b.to_x * 4;
        if (!ram.read(b.source + (b.y + line) * b.source_pitch + b.x * 4, above.data(), b.width * 4) || !ram.read(out, below.data(), b.width * 4)) return true;
        for (size_t n = 0; n < below.size(); ++n) below[n] = uint8_t((above[n] * factor + below[n] * (255 - factor)) / 255);
        ram.write(out, below.data(), b.width * 4);
    }
    return true;
}

void TwoD::solid_rectangle(Rectangle r, uint32_t color) {
    if (r.x < 0) { r.width += r.x; r.x = 0; }
    if (r.y < 0) { r.height += r.y; r.y = 0; }
    const uint32_t format = get(kSurfaces, 0x300), pixel = pixel_bytes(format), pitch = get(kSurfaces, 0x304) >> 16;
    if (r.width <= 0 || r.height <= 0) return;
    if (!pixel) return chip_.unknowns.once("a rectangle on a surface of a format that is not known");
    if (get(kRectangle, 0x2FC) != 3) chip_.unknowns.once("a rectangle with operation " + std::to_string(get(kRectangle, 0x2FC)) + " (3 copies)");
    // The colour comes with 32 bits, or as the surface has it.
    if (get(kRectangle, 0x300) == 3 && pixel == 2) {
        color = format == 4 ? (color >> 8 & 0xF800) | (color >> 5 & 0x07E0) | (color >> 3 & 0x001F) : (color >> 9 & 0x7C00) | (color >> 6 & 0x03E0) | (color >> 3 & 0x001F);
    }
    const KelvinState::Dma memory_out = memory(surface_destination_);
    if (!memory_out.limit) return chip_.unknowns.once("a rectangle without the memory object of its surface");
    const uint32_t base = memory_out.base + get(kSurfaces, 0x30C), x = uint32_t(r.x), y = uint32_t(r.y), width = uint32_t(r.width), height = uint32_t(r.height);
    const Span out = span(base, pitch, x * pixel, y, width * pixel, height);
    if (chip_.front_end.drawn().overlaps(out.base, out.bytes)) {
        // On a surface of the renderer this is a clear of a part of it.
        static const uint32_t kColorFormat[12] = {0, 9, 1, 2, 3, 3, 4, 5, 5, 8, 8, 8};          // of the 3D class, for a format of class 0x62
        KelvinState s;
        s.color = memory_out;
        const auto set = [&](uint32_t method, uint32_t value) { s.registers[method / 4] = value; };
        set(kSurfaceFormat, kColorFormat[format] | 0x100);
        set(kSurfacePitch, pitch);
        set(kColorOffset, get(kSurfaces, 0x30C));
        set(kClipX, (x + width) << 16);
        set(kClipY, (y + height) << 16);
        set(kClearRectX, x | (x + width - 1) << 16);
        set(kClearRectY, y | (y + height - 1) << 16);
        set(kColorClearValue, color);
        return chip_.renderer.clear(s, 0xF0);
    }
    std::vector<uint8_t> line(width * pixel);
    for (size_t n = 0; n < line.size(); ++n) line[n] = uint8_t(color >> 8 * (n % pixel));
    for (uint32_t n = 0; n < height; ++n)
        if (!chip_.host.ram().write(out.base + n * pitch, line.data(), uint32_t(line.size()))) return chip_.unknowns.once("a rectangle on memory that is not there");
}

}  // namespace nue::legacy::xbox::gfx
