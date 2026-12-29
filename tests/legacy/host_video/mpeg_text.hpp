// Headers of MPEG-1, MPEG-2 (H.262, 6.2.2 and 6.2.3) and MPEG-4 part 2 (6.2.3 of ISO/IEC 14496-2), field by field.
#pragma once
#include "bit_writer.hpp"

struct SequenceText {
    uint32_t width = 720, height = 576, aspect = 2, rate = 3;
    bool marker = true;
    bool intra_matrix = false, other_matrix = false;
    bool extended = true;                               // MPEG-2
    uint32_t profile = 4, level = 8;
    bool progressive = false, low_delay = false;
    uint32_t chroma = 1, times = 0, over = 0;           // what the rate is multiplied with and divided by, less one
    uint32_t buffer = 0;
    bool display = false, colours = false;
    uint32_t matrix = 5, seen_width = 720, seen_height = 576;

    Bytes header() const {
        Bits b;
        b.u(12, width & 0xFFF).u(12, height & 0xFFF).u(4, aspect).u(4, rate).u(18, 15000).flag(marker).u(10, buffer).flag(false);
        for (bool there : {intra_matrix, other_matrix}) {
            b.flag(there);
            if (there) for (uint32_t i = 0; i < 64; ++i) b.u(8, 8 + i);
        }
        return section(0xB3, b.written());
    }
    Bytes extension() const {
        Bits b;
        b.u(4, 1).u(4, profile).u(4, level).flag(progressive).u(2, chroma).u(2, width >> 12).u(2, height >> 12).u(12, 0).flag(marker).u(8, 0).flag(low_delay).u(2, times).u(5, over);
        return section(0xB5, b.written());
    }
    Bytes display_extension() const {
        Bits b;
        b.u(4, 2).u(3, 1).flag(colours);
        if (colours) b.u(8, 5).u(8, 4).u(8, matrix);
        b.u(14, seen_width).flag(true).u(14, seen_height).u(3, 0);
        return section(0xB5, b.written());
    }
    Bytes write() const {
        Bytes out = header();
        if (extended) out = out + extension();
        if (extended && display) out = out + section(0xB2, {'n', 'u', 'e'}) + display_extension();
        return out;
    }
};

enum PictureKind : uint32_t { PictureI = 1, PictureP = 2, PictureB = 3, PictureD = 4 };

// structure: 1 the upper field, 2 the lower, 3 a frame; 0: MPEG-1, which has no such extension.
inline Bytes mpeg_picture(uint32_t kind, uint32_t number, uint32_t structure = 3) {
    Bits b;
    b.u(10, number).u(3, kind).u(16, 0xFFFF);
    if (kind == PictureP || kind == PictureB) b.u(4, 7);
    if (kind == PictureB) b.u(4, 7);
    b.u(1, 0);
    Bytes out = section(0x00, b.written());
    if (structure != 0) {
        Bits e;
        e.u(4, 8).u(16, 0x1234).u(2, 0).u(2, structure).u(10, 0x155);
        out = out + section(0xB5, e.written());
    }
    return out + section(0x01, {0x23, 0x45}) + section(0x02, {0x67, 0x89});
}

struct LayerText {
    uint32_t type = 17;                                 // Advanced Simple
    bool versioned = false;
    uint32_t aspect = 1, aspect_width = 0, aspect_height = 0;
    int low_delay = -1;                                 // -1: the control parameters are not there
    bool buffers = false;
    uint32_t shape = 0;
    uint32_t ticks = 25, each = 0;                      // of a picture; 0: the rate is not fixed
    uint32_t each_bits = 5;
    uint32_t width = 640, height = 480;
    bool interlaced = false;

    Bytes write() const {
        Bits b;
        b.flag(false).u(8, type).flag(versioned);
        if (versioned) b.u(4, 2).u(3, 1);
        b.u(4, aspect);
        if (aspect == 15) b.u(8, aspect_width).u(8, aspect_height);
        b.flag(low_delay >= 0);
        if (low_delay >= 0) {
            b.u(2, 1).flag(low_delay != 0).flag(buffers);
            if (buffers) b.u(15, 11).flag(true).u(15, 12).flag(true).u(15, 13).flag(true).u(3, 5).u(11, 14).flag(true).u(15, 15).flag(true);
        }
        b.u(2, shape).flag(true).u(16, ticks).flag(true).flag(each != 0);
        if (each != 0) b.u(each_bits, each);
        b.flag(true).u(13, width).flag(true).u(13, height).flag(true).flag(interlaced);
        b.u(8, 0x55);                                   // overlapped motion, sprites and the rest
        return section(0x20, b.written());
    }
};

enum PlaneKind : uint32_t { PlaneI, PlaneP, PlaneB, PlaneS };
inline Bytes mpeg4_picture(uint32_t kind) { return section(0xB6, Bits().u(2, kind).u(14, 0x1FFF).written()); }
