// The files that people keep discs in, written by the tests out of a TestDisc: GDI, CUE with one file for each track or one for all, CDI in its three versions.
#pragma once

#include "loader_disc.hpp"

namespace loader_test {

inline uint8_t bcd(uint32_t v) { return uint8_t(v / 10 << 4 | v % 10); }

// A whole sector of 2352 bytes (ECMA-130): synchronization, address, mode, data, and the code that finds errors. The one that corrects them is left at 0: nobody reads it here, and test_sector.cpp has it.
inline Bytes raw_sector(const uint8_t* bytes, uint32_t fad, uint8_t mode) {
    Bytes s(2352, 0);
    std::memset(s.data() + 1, 0xFF, 10);
    s[12] = bcd(fad / 75 / 60);
    s[13] = bcd(fad / 75 % 60);
    s[14] = bcd(fad % 75);
    s[15] = mode;
    if (mode == 2) s[18] = s[22] = 8;                              // form 1
    const size_t at = mode == 2 ? 24 : 16, from = mode == 2 ? 16 : 0;
    std::memcpy(s.data() + at, bytes, 2048);
    uint32_t check = 0;
    for (size_t i = from; i < at + 2048; ++i) {
        check ^= s[i];
        for (int bit = 0; bit < 8; ++bit) check = check >> 1 ^ (check & 1 ? 0xD8018001 : 0);
    }
    set_little(s.data() + at + 2048, check);
    return s;
}
// The track as an image keeps it, with this many bytes of each sector.
inline Bytes stored_track(const Track& t, uint32_t sector_bytes, bool high_byte_first = false) {
    Bytes out;
    if (t.audio) {
        out = t.bytes;
        if (high_byte_first) for (size_t i = 0; i + 1 < out.size(); i += 2) std::swap(out[i], out[i + 1]);
        return out;
    }
    if (sector_bytes == 2048) return t.bytes;
    for (uint32_t fad = t.first - t.pause; fad < t.end(); ++fad) {
        const Bytes s = raw_sector(t.sector(fad), fad, t.mode);
        const size_t from = sector_bytes == 2336 ? 16 : 0;
        out.insert(out.end(), s.begin() + std::ptrdiff_t(from), s.end());
        if (sector_bytes == 2448) out.resize(out.size() + 96, 0xA5);          // subcode
    }
    return out;
}

inline std::string time_text(uint32_t frames) {
    char text[32];
    std::snprintf(text, sizeof text, "%02u:%02u:%02u", unsigned(frames / 75 / 60), unsigned(frames / 75 % 60), unsigned(frames % 75));
    return text;
}
inline std::string type_text(const Track& t, uint32_t sector_bytes) { return t.audio ? "AUDIO" : "MODE" + std::to_string(t.mode) + "/" + std::to_string(sector_bytes); }

// Pauses are not in a GDI: what its files do not cover is read as zeros.
inline std::string write_gdi(const Folder& folder, const TestDisc& disc, uint32_t sector_bytes, const std::string& name = "disc") {
    std::string text = std::to_string(disc.tracks.size()) + "\r\n";
    for (size_t i = 0; i < disc.tracks.size(); ++i) {
        Track t = disc.tracks[i];
        const std::string file = name + " track 0" + std::to_string(i + 1) + (t.audio ? ".raw" : ".bin");
        t.bytes.erase(t.bytes.begin(), t.bytes.begin() + std::ptrdiff_t(size_t(t.pause) * t.sector_bytes()));
        t.pause = 0;
        folder.write(file, stored_track(t, sector_bytes));
        text += std::to_string(i + 1) + " " + std::to_string(t.first - 150) + (t.audio ? " 0 2352" : " 4 " + std::to_string(sector_bytes)) + " \"" + file + "\" 0\r\n";
    }
    return folder.write(name + ".gdi", text);
}

// One file for each track, with its pause at its beginning: how the archives of discs do it, for GD-ROMs and for CDs with several sessions. Distances between tracks that are not in a file are PREGAPs here.
inline std::string write_cue(const Folder& folder, const TestDisc& disc, uint32_t sector_bytes, const std::string& name = "disc") {
    std::string text = "\xEF\xBB\xBF" "CATALOG 0000000000000\r\n";
    uint32_t end = 150;
    for (size_t i = 0; i < disc.tracks.size(); ++i) {
        const Track& t = disc.tracks[i];
        const bool begins = !i || disc.tracks[i - 1].session != t.session;
        const std::string file = name + " (Track " + std::to_string(i + 1) + ").bin";
        folder.write(file, stored_track(t, sector_bytes));
        const uint32_t gap = t.first - t.pause - end;
        if (begins && disc.gd_rom) text += t.session == 1 ? "REM SINGLE-DENSITY AREA\r\n" : "REM HIGH-DENSITY AREA\r\n";
        if (begins && !disc.gd_rom) {
            char number[8];
            std::snprintf(number, sizeof number, "%02u", unsigned(t.session));
            if (i) text += "REM LEAD-OUT 01:30:00\r\n";
            text += std::string("REM SESSION ") + number + "\r\n";
            if (i) text += "REM LEAD-IN 01:00:00\r\nREM PREGAP 00:02:00\r\n";
        }
        text += "FILE \"" + file + "\" BINARY\r\n  TRACK 0" + std::to_string(i + 1) + " " + type_text(t, sector_bytes) + "\r\n";
        if (gap && !begins) text += "    PREGAP " + time_text(gap) + "\r\n";
        if (t.pause) text += "    INDEX 00 00:00:00\r\n";
        text += "    INDEX 01 " + time_text(t.pause) + "\r\n";
        end = t.end();
    }
    return folder.write(name + ".cue", text);
}

// Both sessions in one file, with LEAD-OUT as a place in it. `gaps`: the file has what lies between them (.bin); without it the times count it all the same (.img).
inline std::string write_cue_of_one_file(const Folder& folder, const TestDisc& disc, bool gaps, const std::string& name) {
    const std::string file = name + (gaps ? ".bin" : ".img");
    std::string text = "FILE \"" + file + "\" BINARY\n";
    Bytes all;
    uint32_t end = 150;
    for (size_t i = 0; i < disc.tracks.size(); ++i) {
        const Track& t = disc.tracks[i];
        if (gaps) all.resize(all.size() + size_t(t.first - t.pause - end) * 2352, 0xDD);
        add(all, stored_track(t, 2352));
        char numbers[64];
        std::snprintf(numbers, sizeof numbers, "REM SESSION %02u\n  TRACK %02u ", unsigned(t.session), unsigned(i + 1));
        if (i) text += "REM LEAD-OUT " + time_text(end - 150) + "\n";
        text += numbers + type_text(t, 2352) + "\n    INDEX 01 " + time_text(t.first - 150) + "\n";
        end = t.end();
    }
    folder.write(file, all);
    return folder.write(name + ".cue", text);
}

// `tail`: of version 2, where the readers of the format do not agree; `end`: whether what follows the last session is there; `pause`: before every track, 150 in the images that there are.
inline Bytes cdi_image(const TestDisc& disc, uint32_t version, size_t tail = 29, bool end = true, uint32_t data_bytes = 2336, uint32_t pause = 150) {
    static const uint8_t kMark[20] = {0, 0, 1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF};
    Bytes tracks, d;
    const auto fill = [&](size_t count, uint8_t byte = 0x3C) { d.resize(d.size() + count, byte); };
    const bool v2 = version == 0x80000004;
    const uint8_t sessions = disc.tracks.back().session;
    little(d, sessions, 2);
    for (uint8_t session = 1; session <= sessions; ++session) {
        uint32_t count = 0, begin = 0;
        for (const Track& t : disc.tracks) if (t.session == session) { if (!count) begin = t.first - 150; ++count; }
        little(d, count, 2);
        for (size_t i = 0; i < disc.tracks.size(); ++i) {
            const Track& t = disc.tracks[i];
            if (t.session != session) continue;
            const uint32_t bytes = t.audio ? 2352 : data_bytes;
            Track whole = t;
            whole.bytes = Bytes(size_t(pause) * t.sector_bytes(), 0xE7);
            whole.pause = pause;
            Track kept = t;
            kept.bytes.erase(kept.bytes.begin(), kept.bytes.begin() + std::ptrdiff_t(size_t(t.pause) * t.sector_bytes()));
            add(whole.bytes, kept.bytes);
            add(tracks, stored_track(whole, bytes));
            if (i % 2) { little(d, 1, 4); fill(8); } else little(d, 0, 4);
            d.insert(d.end(), kMark, kMark + 20);
            fill(4);
            const std::string name = "C:\\somewhere\\image.cdi";
            d.push_back(uint8_t(name.size()));
            d.insert(d.end(), name.begin(), name.end());
            fill(19);
            if (v2) little(d, 0x514C8, 4); else { little(d, 0x80000000, 4); little(d, 0x514C8, 4); little(d, 0x980000, 4); }
            fill(2);
            little(d, pause, 4);
            little(d, whole.sectors() - pause, 4);
            fill(6);
            little(d, t.audio ? 0 : t.mode, 4);
            fill(4);
            little(d, session - 1u, 4);
            little(d, i, 4);
            little(d, t.first - pause, 4);
            little(d, whole.sectors(), 4);
            fill(16);
            little(d, bytes == 2048 ? 0 : bytes == 2336 ? 1 : bytes == 2352 ? 2 : 4, 4);
            fill(v2 ? tail : 34, 0);
            if (!v2) { if (i % 2) { little(d, 0, 4); } else { little(d, 0xFFFFFFFF, 4); fill(78); } }
        }
        fill(8);
        little(d, begin, 4);
        if (!v2) fill(1);
    }
    if (end) { little(d, 0, 2); little(d, 0, 4); d.insert(d.end(), kMark, kMark + 20); fill(40); }
    const size_t header = tracks.size(), size = d.size() + 8;
    add(tracks, d);
    little(tracks, version, 4);
    little(tracks, version == 0x80000006 ? size : header, 4);
    return tracks;
}

}  // namespace loader_test
