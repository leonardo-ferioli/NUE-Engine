// The formats are those of the Linux Standard Base ("Exception Frames", ".eh_frame_hdr") and of the Itanium C++ ABI's tables of call sites, as GCC and clang write them for
// AArch64. Everything is read through one bounded cursor: a table that is cut off or points nowhere ends in a sentence, not in memory of somebody else.
//
// After landing_pads() and _lsda() of valentderah/totk-pc-recomp b0bafd03e489, recomp/jumptables.py: Copyright (c) 2026 Valiantsin Dzerakh, MIT
// (licenses/totk-pc-recomp-MIT.txt). Added: the index, damage, indirect pointers.
#include "a64/analyse/eh_frame.hpp"

#include <algorithm>
#include <stdexcept>

namespace nue::legacy::arm::tool::a64::find {
namespace {

struct Damaged : std::runtime_error { using runtime_error::runtime_error; };

enum : uint8_t { kOmitted = 0xFF, kIndirect = 0x80, kRelative = 0x10, kToData = 0x30, kToFunction = 0x40 };      // DW_EH_PE_omit, indirect, pcrel, datarel, funcrel

class Cursor {
public:
    Cursor(const Program& program, uint64_t at, uint64_t end = kNowhere) : program_(program), at_(at), end_(end) {}
    uint64_t at() const { return at_; }
    void seek(uint64_t at) { at_ = at; }
    void stop_at(uint64_t end) { end_ = end; }
    uint64_t left() const { return end_ > at_ ? end_ - at_ : 0; }
    uint64_t number(uint32_t bytes) {
        const std::span<const uint8_t> b = bytes <= left() ? program_.bytes(at_, bytes) : std::span<const uint8_t>();
        if (b.size() != bytes) throw Damaged(fmt::format("the table goes on at {:X}, where the file has nothing", at_));
        uint64_t v = 0;
        for (size_t i = bytes; i-- > 0;) v = v << 8 | b[i];
        at_ += bytes;
        return v;
    }
    uint64_t uleb() {
        uint64_t v = 0;
        for (uint32_t shift = 0;; shift += 7) {
            const uint64_t b = number(1);
            if (shift > 63) throw Damaged(fmt::format("a number without an end at {:X}", at_));
            v |= (b & 0x7F) << shift;
            if (!(b & 0x80)) return v;
        }
    }
    int64_t sleb() {
        uint64_t v = 0;
        for (uint32_t shift = 0;;) {
            const uint64_t b = number(1);
            if (shift > 63) throw Damaged(fmt::format("a number without an end at {:X}", at_));
            v |= (b & 0x7F) << shift;
            shift += 7;
            if (b & 0x80) continue;
            if (b & 0x40 && shift < 64) v |= ~uint64_t(0) << shift;
            return int64_t(v);
        }
    }
    // An encoded pointer. `data`: what datarel counts from; `function`: what funcrel does. A stored 0 stays 0: it says "none".
    uint64_t pointer(uint8_t encoding, uint64_t data, uint64_t function = 0) {
        if (encoding == kOmitted) return 0;
        const uint64_t here = at_;
        uint64_t v = 0;
        switch (encoding & 0x0F) {
            case 0x00: case 0x04: case 0x0C: v = number(8); break;
            case 0x01: v = uleb(); break;
            case 0x02: v = number(2); break;
            case 0x03: v = number(4); break;
            case 0x09: v = uint64_t(sleb()); break;
            case 0x0A: v = uint64_t(int64_t(int16_t(number(2)))); break;
            case 0x0B: v = uint64_t(int64_t(int32_t(number(4)))); break;
            default: throw Damaged(fmt::format("a pointer of the unknown form {:02X} at {:X}", encoding, here));
        }
        if (!v) return 0;
        switch (encoding & 0x70) {
            case 0x00: break;
            case kRelative: v += here; break;
            case kToData: v += data; break;
            case kToFunction: v += function; break;
            default: throw Damaged(fmt::format("a pointer of the unknown form {:02X} at {:X}", encoding, here));
        }
        if (encoding & kIndirect) {                                             // the address of a pointer, which the loader fills
            const auto it = std::find_if(program_.pointers.begin(), program_.pointers.end(), [&](const Pointer& p) { return p.at == v; });
            v = it == program_.pointers.end() ? 0 : it->target;
        }
        return v;
    }
private:
    const Program& program_;
    uint64_t at_, end_;
};

struct Common { uint8_t pointers = 0, language = kOmitted; bool has_data = false; };                           // of a CIE: how its FDEs write their fields

class Reader {
public:
    Reader(const Program& program, UnwindTables& out) : program_(program), out_(out) {}
    void read(uint64_t header) {
        Cursor c(program_, header);
        const uint64_t version = c.number(1);
        const uint8_t to_frames = uint8_t(c.number(1)), counted = uint8_t(c.number(1)), entries = uint8_t(c.number(1));
        if (version != 1) throw Damaged(fmt::format("version {} of the index of unwind records at {:X} (1 is known)", version, header));
        const uint64_t frames = c.pointer(to_frames, header);
        const uint64_t count = counted == kOmitted ? 0 : c.pointer(counted, header);
        // The index has every record, sorted, for the unwinder. Only a table without one is read as the row that it is, up to the 0 at its end.
        const uint32_t size = (entries & 0x0F) == 0x0B || (entries & 0x0F) == 0x03 ? 8 : 16;
        if (entries != kOmitted && count) {
            if (count > 0x1000000 || program_.bytes(c.at(), count * size).size() != count * size) problem(fmt::format("the index of unwind records at {:X} has {} entries, more than the file", header, count));
            else {
                for (uint64_t k = 0; k < count; ++k) {
                    const uint64_t start = c.pointer(entries, header), at = c.pointer(entries, header);
                    guarded([&] { record(at, start); });
                }
                return;
            }
        }
        if (frames) guarded([&] { records(frames); });
    }
private:
    template <class F> void guarded(const F& f) {
        try { f(); } catch (const Damaged& e) { problem(e.what()); }
    }
    void problem(std::string text) { if (out_.problems.size() < 20) out_.problems.push_back(std::move(text)); }
    void records(uint64_t at) {
        const Segment* const s = program_.find(at);
        const uint64_t end = s ? s->address + s->bytes.size() : 0;
        while (at + 4 <= end) {
            const uint64_t next = record(at);
            if (!next) return;
            if (next <= at || next > end) throw Damaged(fmt::format("the unwind record at {:X} goes on until {:X}, past the end of its segment", at, next));
            at = next;
        }
        out_.notes.push_back(fmt::format("the records go on to the end of their segment at {:X}, without the 0 that ends them: the file may be cut there", end));
    }
    // One CIE or FDE; where the next one begins, or 0 at the end.
    uint64_t record(uint64_t at, uint64_t named = kNowhere) {                   // named: the start that the index gives
        Cursor c(program_, at);
        uint64_t length = c.number(4);
        if (!length) return 0;
        const bool wide = length == 0xFFFFFFFF;
        if (wide) length = c.number(8);
        const uint64_t body = c.at(), end = body + length;
        if (length > 0x10000000) throw Damaged(fmt::format("an unwind record of {:X} bytes at {:X}", length, at));
        c.stop_at(end);
        const uint64_t id = c.number(wide ? 8 : 4);
        if (!id) return end;                                                    // a CIE: read when an FDE asks for it
        const Common& common = cie(body - id);
        const uint64_t start = c.pointer(common.pointers, 0);
        const uint64_t size = c.pointer(common.pointers & 0x0F, 0);
        const uint64_t extra = common.has_data ? c.uleb() : 0;
        uint64_t language = 0;
        if (common.has_data && common.language != kOmitted && extra) language = c.pointer(common.language, 0, start);
        if (!start && !size) return end;                                        // what a linker leaves of a function that it dropped
        if (named != kNowhere && named != start) problem(fmt::format("the index of unwind records has {:X} for the function at {:X} (its record is at {:X})", named, start, at));
        const Segment* const s = program_.find(start);
        if (!s || !s->execute || size > s->address + s->bytes.size() - start || start & 3) {
            problem(fmt::format("the unwind record at {:X} is of a function at {:X} with {:X} bytes, where there is no code", at, start, size));
            return end;
        }
        Unwound f;
        f.start = uint32_t(start);
        f.size = uint32_t(size);
        if (language) guarded([&] { calls(language, f); });
        out_.functions.push_back(std::move(f));
        return end;
    }

    const Common& cie(uint64_t at) {
        const auto it = commons_.find(at);
        if (it != commons_.end()) return it->second;
        Common r;
        Cursor c(program_, at);
        uint64_t length = c.number(4);
        const bool wide = length == 0xFFFFFFFF;
        if (wide) length = c.number(8);
        c.stop_at(c.at() + length);
        if (c.number(wide ? 8 : 4)) throw Damaged(fmt::format("an unwind record says that the one at {:X} describes it, which is none of that kind", at));
        const uint64_t version = c.number(1);
        if (version != 1 && version != 3 && version != 4) throw Damaged(fmt::format("version {} of an unwind record at {:X}", version, at));
        std::string augmentation;
        while (const char letter = char(c.number(1))) augmentation += letter;
        if (version == 4) c.number(2);                                          // sizes of addresses and segments
        c.uleb();                                                               // alignment of code, of data
        c.sleb();
        if (version == 1) c.number(1);                                          // the register of the return address
        else c.uleb();
        if (!augmentation.empty() && augmentation[0] == 'z') {
            c.uleb();
            r.has_data = true;
            for (const char letter : augmentation.substr(1)) {
                if (letter == 'L') r.language = uint8_t(c.number(1));
                else if (letter == 'R') r.pointers = uint8_t(c.number(1));
                else if (letter == 'P') { const uint8_t encoding = uint8_t(c.number(1)); c.pointer(encoding & ~kIndirect, 0); }        // the personality: __gxx_personality_v0
                else if (letter != 'S' && letter != 'B' && letter != 'G') break;                                                       // a signal's frame, keys, tags: no data
            }
        } else if (!augmentation.empty()) throw Damaged(fmt::format("an unwind record at {:X} of the unknown kind \"{}\"", at, augmentation));
        return commons_.emplace(at, r).first->second;
    }
    // The table of a C or C++ function in .gcc_except_table: rows of (from, bytes, landing pad, action). Only where something lands matters here.
    void calls(uint64_t at, Unwound& f) {
        Cursor c(program_, at);
        const uint8_t to_pads = uint8_t(c.number(1));
        uint64_t base = f.start;
        if (to_pads != kOmitted) base = c.pointer(to_pads, 0, f.start);
        if (uint8_t(c.number(1)) != kOmitted) c.uleb();                         // where the types are
        const uint8_t encoding = uint8_t(c.number(1));
        const uint64_t bytes = c.uleb(), end = c.at() + bytes;
        if (bytes > 0x1000000) throw Damaged(fmt::format("a table of calls of {:X} bytes at {:X}", bytes, at));
        c.stop_at(end);
        while (c.at() < end) {
            const uint64_t from = c.pointer(encoding & 0x0F, 0), size = c.pointer(encoding & 0x0F, 0), pad = c.pointer(encoding & 0x0F, 0);
            c.uleb();
            if (!pad) continue;
            const uint64_t to = base + pad;
            const Segment* const s = program_.find(to);
            if (!s || !s->execute || to & 3 || from > f.size || size > f.size - from) {
                throw Damaged(fmt::format("the table of calls at {:X} (of the function at {:X}) has a call at {:X} whose exceptions land at {:X}, outside", at, f.start, f.start + from, to));
            }
            f.pads.push_back({uint32_t(to), uint32_t(f.start + from), uint32_t(f.start + from + size)});
        }
    }

    const Program& program_;
    UnwindTables& out_;
    std::map<uint64_t, Common> commons_;
};

}  // namespace

UnwindTables read_unwind_tables(const Program& program) {
    UnwindTables out;
    if (program.eh_frame_header == kNowhere) return out;
    Reader reader(program, out);
    try { reader.read(program.eh_frame_header); } catch (const Damaged& e) { out.problems.push_back(e.what()); }
    std::stable_sort(out.functions.begin(), out.functions.end(), [](const Unwound& a, const Unwound& b) { return a.start < b.start; });
    std::vector<Unwound> once;
    for (Unwound& f : out.functions) {
        if (once.empty() || once.back().start != f.start) { once.push_back(std::move(f)); continue; }
        if (once.back().size != f.size) out.problems.push_back(fmt::format("two unwind records for the function at {:X}, with {:X} and {:X} bytes", f.start, once.back().size, f.size));
        once.back().size = std::max(once.back().size, f.size);
        once.back().pads.insert(once.back().pads.end(), f.pads.begin(), f.pads.end());
    }
    out.functions = std::move(once);
    return out;
}

}  // namespace nue::legacy::arm::tool::a64::find
