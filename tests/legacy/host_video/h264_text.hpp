// Parameter sets and slice headers of H.264, written field by field in the order of 7.3.2.1, 7.3.2.2, 7.3.3 and annex E.
#pragma once
#include "bit_writer.hpp"

#include <optional>

struct VuiText {
    int shape = -1;                                     // aspect_ratio_idc; -1: not there
    uint32_t shape_width = 0, shape_height = 0;         // for 255
    bool overscan = false;
    bool signal = false, full_range = false, colours = false;
    uint32_t primaries = 2, transfer = 2, matrix = 2;
    bool chroma_place = false;
    bool timing = false, fixed = false;
    uint32_t units = 0, scale = 0;
    uint32_t nal_buffers = 0, vcl_buffers = 0;          // cpb_cnt; 0: no such parameters
    bool restriction = false;
    uint32_t reorder = 0, buffering = 0;

    static void hrd(Bits& b, uint32_t buffers) {
        b.flag(buffers != 0);
        if (buffers == 0) return;
        b.ue(buffers - 1).u(4, 3).u(4, 5);
        for (uint32_t i = 0; i < buffers; ++i) b.ue(12344 + i).ue(999 + i).flag(i & 1);
        b.u(5, 23).u(5, 22).u(5, 21).u(5, 24);
    }
    void write(Bits& b) const {
        b.flag(shape >= 0);
        if (shape >= 0) b.u(8, uint32_t(shape));
        if (shape == 255) b.u(16, shape_width).u(16, shape_height);
        b.flag(overscan);
        if (overscan) b.flag(true);
        b.flag(signal);
        if (signal) {
            b.u(3, 5).flag(full_range).flag(colours);
            if (colours) b.u(8, primaries).u(8, transfer).u(8, matrix);
        }
        b.flag(chroma_place);
        if (chroma_place) b.ue(1).ue(4);
        b.flag(timing);
        if (timing) b.u(32, units).u(32, scale).flag(fixed);
        hrd(b, nal_buffers);
        hrd(b, vcl_buffers);
        if (nal_buffers || vcl_buffers) b.flag(true);
        b.flag(true);                                   // pic_struct_present_flag
        b.flag(restriction);
        if (restriction) b.flag(true).ue(2).ue(1).ue(16).ue(15).ue(reorder).ue(buffering);
    }
};

struct SpsText {
    uint32_t profile = 100, constraints = 0, level = 41, id = 0;
    uint32_t chroma = 1;
    bool planes_apart = false;
    uint32_t luma_bits = 8, chroma_bits = 8;
    std::vector<std::vector<int32_t>> lists;            // the numbers of each scaling list as they are written; empty: the list is not there
    uint32_t frame_number_bits = 4;
    uint32_t order_type = 0, order_bits = 8;
    bool no_deltas = false;
    int32_t offset_other = 0, offset_bottom = 0;
    std::vector<int32_t> cycle;
    uint32_t references = 4;
    uint32_t across = 120, down = 68;                   // macroblocks; pairs of them where there are fields
    bool frames_only = true, adaptive = false;
    std::vector<uint32_t> crop;                         // left, right, top, bottom; empty: not there
    std::optional<VuiText> vui;

    Bytes write() const {
        Bits b;
        b.u(8, profile).u(8, constraints).u(8, level).ue(id);
        if (profile == 100 || profile == 110 || profile == 122 || profile == 244) {
            b.ue(chroma);
            if (chroma == 3) b.flag(planes_apart);
            b.ue(luma_bits - 8).ue(chroma_bits - 8).flag(false);
            b.flag(!lists.empty());
            for (const std::vector<int32_t>& list : lists) {
                b.flag(!list.empty());
                for (int32_t delta : list) b.se(delta);
            }
        }
        b.ue(frame_number_bits - 4).ue(order_type);
        if (order_type == 0) b.ue(order_bits - 4);
        if (order_type == 1) {
            b.flag(no_deltas).se(offset_other).se(offset_bottom).ue(uint32_t(cycle.size()));
            for (int32_t offset : cycle) b.se(offset);
        }
        b.ue(references).flag(false).ue(across - 1).ue(down - 1).flag(frames_only);
        if (!frames_only) b.flag(adaptive);
        b.flag(true).flag(!crop.empty());
        for (uint32_t side : crop) b.ue(side);
        b.flag(vui.has_value());
        if (vui) vui->write(b);
        return nal(0x67, b.stop().written());
    }
};

struct PpsText {
    uint32_t id = 0, sps = 0;
    bool order_of_bottom = false;
    uint32_t groups = 1, group_type = 0, group_units = 0;
    uint32_t references[2] = {1, 1};
    bool weighted = false;
    uint32_t weighted_b = 0;
    bool redundant = false;

    Bytes write() const {
        Bits b;
        b.ue(id).ue(sps).flag(true).flag(order_of_bottom).ue(groups - 1);
        if (groups > 1) {
            b.ue(group_type);
            if (group_type == 0) for (uint32_t i = 0; i < groups; ++i) b.ue(i + 7);
            if (group_type == 2) for (uint32_t i = 0; i + 1 < groups; ++i) b.ue(i).ue(i + 30);
            if (group_type >= 3 && group_type <= 5) b.flag(true).ue(11);
            if (group_type == 6) {
                b.ue(group_units - 1);
                for (uint32_t i = 0; i < group_units; ++i) b.u(uint32_t(std::bit_width(groups - 1)), i % groups);
            }
        }
        b.ue(references[0] - 1).ue(references[1] - 1).flag(weighted).u(2, weighted_b);
        b.se(-3).se(0).se(2).flag(true).flag(false).flag(redundant);
        b.flag(true).flag(false).se(2);                 // the 8x8 transform
        return nal(0x68, b.stop().written());
    }
};

enum SliceKind : uint32_t { SliceP, SliceB, SliceI, SliceSP, SliceSI };

struct SliceText {
    uint32_t kind = SliceI;                             // five more: all slices of the picture are alike
    bool idr = false, reference = true;
    bool part = false;                                  // data partition A
    uint32_t first = 0;                                 // macroblock
    uint32_t pps = 0;
    uint32_t frame_number = 0;
    bool field = false, bottom = false;
    uint32_t order_low = 0;
    int32_t delta_bottom = 0, delta[2] = {0, 0};
    uint32_t spare = 0;
    uint32_t references[2] = {0, 0};                    // 0: as the picture set says
    std::vector<uint32_t> list_changes[2];              // pairs: what, and by how much
    std::vector<uint32_t> operations;                   // memory management: each with its numbers, without the 0 at the end

    Bytes write(const SpsText& s, const PpsText& p) const {
        Bits b;
        b.ue(first).ue(kind).ue(pps);
        if (s.planes_apart) b.u(2, 1);
        b.u(s.frame_number_bits, frame_number);
        if (!s.frames_only) {
            b.flag(field);
            if (field) b.flag(bottom);
        }
        if (idr) b.ue(77);
        if (s.order_type == 0) {
            b.u(s.order_bits, order_low);
            if (p.order_of_bottom && !field) b.se(delta_bottom);
        }
        if (s.order_type == 1 && !s.no_deltas) {
            b.se(delta[0]);
            if (p.order_of_bottom && !field) b.se(delta[1]);
        }
        if (p.redundant) b.ue(spare);
        const uint32_t k = kind % 5;
        if (k == SliceB) b.flag(true);
        if (k == SliceP || k == SliceSP || k == SliceB) {
            uint32_t count[2] = {p.references[0], p.references[1]};
            b.flag(references[0] != 0);
            if (references[0] != 0) {
                b.ue(references[0] - 1);
                count[0] = references[0];
                if (k == SliceB) b.ue(references[1] - 1);
                if (k == SliceB) count[1] = references[1];
            }
            for (int list = 0; list < (k == SliceB ? 2 : 1); ++list) {
                b.flag(!list_changes[list].empty());
                if (list_changes[list].empty()) continue;
                for (uint32_t number : list_changes[list]) b.ue(number);
                b.ue(3);
            }
            const bool chroma = s.chroma != 0 && !s.planes_apart;
            if (k == SliceB ? p.weighted_b == 1 : p.weighted) {
                b.ue(5);
                if (chroma) b.ue(4);
                for (int list = 0; list < (k == SliceB ? 2 : 1); ++list)
                    for (uint32_t i = 0; i < count[list]; ++i) {
                        b.flag(i & 1);
                        if (i & 1) b.se(-128).se(127);
                        if (!chroma) continue;
                        b.flag(!(i & 1));
                        if (!(i & 1)) b.se(-7).se(12).se(100).se(-100);
                    }
            }
        }
        if (reference && idr) b.flag(false).flag(false);
        if (reference && !idr) {
            b.flag(!operations.empty());
            for (uint32_t number : operations) b.ue(number);
            if (!operations.empty()) b.ue(0);
        }
        b.bytes({0x5A, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x03, 0xC3});       // what would be macroblocks, with what has to be kept apart from start codes
        const uint8_t type = idr ? 5 : part ? 2 : 1;
        return nal(uint8_t((reference ? 0x40 : 0) | type), b.stop().written());
    }
};
