// .eh_frame of an ELF image: the extent of every function, and from the tables behind it (.gcc_except_table) the landing pads, where a function goes on when
// an exception comes through it (image.h).
//
// PT_GNU_EH_FRAME should name a header that says where .eh_frame is, with a table of all its entries sorted by function behind it. PlayStation 4's files do not
// keep to that: what is named can begin some bytes before the header, and the numbers in the header then count from there; or it is the table alone, and
// .eh_frame ends right before it. So the header is tried in every place it can be, and when none leads to .eh_frame it is looked for by its own form: entries
// that end in an entry of length 0, each about code of the image.
#include "dwarf.h"
#include "pe.h"                                            // damaged()

#include <algorithm>
#include <iterator>
#include <map>
#include <string>

namespace nue::x64recomp {
namespace {

constexpr uint32_t kUsualHeader = 0x3B031B01;              // version 1 and the three forms that every linker writes
constexpr uint32_t kLongLength = 0xFFFFFFFF;               // the length is in the 8 bytes that follow
constexpr uint32_t kSmallestCommon = 9, kLargestCommon = 4096;               // bytes behind the length of an entry that others share; to look for one

// One length in .eh_frame: its end, an entry that several functions share, or the one of a function.
struct Record {
    enum Kind : uint8_t { Damaged, End, Common, Function };
    Kind kind = Damaged;
    uint64_t at = 0, end = 0;
    uint64_t body = 0;                                     // behind the length
    uint64_t common = 0;                                   // Function: where the entry is that it shares with others
};
struct Common { bool good = false, sized = false; uint8_t code = kWord, data_area = kOmitted; };                  // the forms of the addresses in its functions
struct Described { uint64_t at = 0, begin = kNone, end = 0, data_area = kNone; };                                 // begin kNone: it describes nothing

class Reader {
public:
    Reader(Image& image, uint64_t header, uint64_t header_bytes, std::string& error)
        : image_(image), header_(header), header_end_(header == kNone ? 0 : header + header_bytes), error_(error) {}

    bool run() {
        if (!(find_header() ? read_named() : search())) return false;
        arrange();
        for (const Described& f : kept_) if (f.data_area != kNone && !landing_pads(f)) return false;
        auto& points = image_.resume_points;
        std::sort(points.begin(), points.end(), [](const ResumePoint& a, const ResumePoint& b) { return a.rva < b.rva; });
        points.erase(std::unique(points.begin(), points.end(), [](const ResumePoint& a, const ResumePoint& b) { return a.rva == b.rva; }), points.end());
        return true;
    }

private:
    // ---- entries
    // Where .eh_frame ends at the latest: with its segment, or where the header begins if that is behind it.
    uint64_t limit_of(uint64_t at) const {
        const Section* s = image_.section_of(at);
        if (!s) return at;
        const uint64_t end = std::min<uint64_t>(s->rva + s->size, image_.memory.size());
        return header_ != kNone && header_ > at && header_ < end ? header_ : end;
    }

    Record record_at(uint64_t at, uint64_t limit) const {
        Record r;
        r.at = at;
        DwarfReader in(image_, at, limit);
        uint64_t length = in.number<uint32_t>();
        if (in.good() && length == 0) { r.kind = Record::End; r.end = in.at(); return r; }
        if (length == kLongLength) length = in.number<uint64_t>();
        if (!in.good() || length < 4 || length > in.left()) return r;
        r.body = in.at();
        r.end = r.body + length;
        const uint32_t distance = in.number<uint32_t>();   // back from here to the shared entry, 0 in a shared entry
        if (distance == 0) r.kind = Record::Common;
        else if (distance <= r.body) { r.kind = Record::Function; r.common = r.body - distance; }
        return r;
    }

    const Common& common_at(uint64_t at) {
        const auto [it, fresh] = commons_.try_emplace(at);
        if (fresh) it->second.good = read_common(at, it->second);
        return it->second;
    }
    bool read_common(uint64_t at, Common& out) const {
        const Record r = record_at(at, limit_of(at));
        if (r.kind != Record::Common) return false;
        DwarfReader in(image_, r.body + 4, r.end);
        const uint8_t version = in.number<uint8_t>();
        if (version != 1 && version != 3) return false;
        std::string letters;
        for (uint8_t c; (c = in.number<uint8_t>()) != 0;) { if (letters.size() == 8) return false; letters += static_cast<char>(c); }
        in.uleb();                                         // units of code and of the stack, and the register of the return address: for the unwinder
        in.sleb();
        if (version == 1) in.number<uint8_t>(); else in.uleb();
        if (letters.empty()) return in.good();
        if (letters[0] != 'z') return false;
        out.sized = true;
        const uint64_t bytes = in.uleb();
        if (bytes > in.left()) return false;
        const uint64_t end = in.at() + bytes;
        for (const char c : letters.substr(1)) {
            switch (c) {
            case 'R': out.code = in.number<uint8_t>(); break;
            case 'L': out.data_area = in.number<uint8_t>(); break;
            case 'P': {                                    // the routine that reads the data area
                const uint8_t form = in.number<uint8_t>();
                if ((form & kFromMask) == kAligned) return false;                           // no compiler of the console writes it
                in.value(form);
                break;
            }
            case 'S': case 'B': case 'G': break;           // the frame of a signal; signed addresses and tagged stacks on ARM64
            default: return false;
            }
        }
        return in.good() && in.at() <= end && !(out.code & kIndirect);
    }

    // False: why_ says what is wrong with it.
    bool read_function(const Record& r, Described& f) {
        const auto wrong = [&](const char* what) { why_ = what; return false; };
        const Common& shared = common_at(r.common);
        if (!shared.good) return wrong("an entry of .eh_frame refers to a shared one that is none, or of an unknown form");
        DwarfReader in(image_, r.body + 4, r.end);
        f.at = r.at;
        const uint64_t begin = in.address(shared.code), bytes = in.value(shared.code & kFormMask), extra = shared.sized ? in.uleb() : 0;
        if (!in.good() || extra > in.left()) return wrong("an entry of .eh_frame ends too early");
        if (extra && shared.data_area != kOmitted) f.data_area = in.address(shared.data_area);
        if (!in.good()) return wrong("an entry of .eh_frame ends too early");
        // What some linkers leave of a function that nobody used: no address, no length, or the address 0 where nothing can be.
        if (begin == kNone || bytes == 0 || (image_.preferred_base != 0 && begin + image_.preferred_base == 0)) return true;
        const Section* s = image_.section_of(begin);
        if (!s || !s->execute || bytes > s->size - (begin - s->rva)) return wrong("an entry of .eh_frame is not about code");
        if (f.data_area != kNone && !image_.section_of(f.data_area)) return wrong("an entry of .eh_frame has its table of landing pads outside the image");
        f.begin = begin;
        f.end = begin + bytes;
        return true;
    }

    // Entry by entry from `at` to the end of .eh_frame. False: `stopped` is where that makes no sense any more, and why_ says what is wrong there.
    bool walk(uint64_t at, uint64_t limit, std::vector<Described>& out, uint64_t& entries, uint64_t& stopped) {
        for (; limit - at >= 4;) {
            const Record r = record_at(at, limit);
            stopped = at;
            if (r.kind == Record::Damaged) { why_ = "an entry of .eh_frame is longer than what is left of it"; return false; }
            if (r.kind == Record::End) { stopped = r.end; return true; }
            if (r.kind == Record::Common) {
                if (!common_at(at).good) { why_ = "a shared entry of .eh_frame is of an unknown form"; return false; }
            } else {
                Described f;
                if (!read_function(r, f)) return false;
                ++entries;
                if (f.begin != kNone) out.push_back(f);
            }
            at = r.end;
        }
        stopped = at;
        return true;
    }

    // ---- where .eh_frame is
    // A header at `at` whose numbers count as if it were at `zero`.
    bool header_at(uint64_t at, uint64_t zero) {
        DwarfReader in(image_, at, header_end_);
        const uint8_t version = in.number<uint8_t>(), frame_form = in.number<uint8_t>(), count_form = in.number<uint8_t>(), table_form = in.number<uint8_t>();
        if (version != 1 || frame_form == kOmitted) return false;
        uint64_t frame = in.address(frame_form, zero);
        if (frame == kNone) return false;
        if ((frame_form & kFromMask) == kFromPlace) frame -= at - zero;
        const uint64_t count = count_form == kOmitted ? 0 : in.value(count_form);
        if (!in.good()) return false;
        const Record first = record_at(frame, limit_of(frame));
        if (!(first.kind == Record::End && count == 0) && !(first.kind == Record::Common && common_at(frame).good)) return false;
        frame_ = frame;
        count_ = count;
        zero_ = zero;
        table_ = table_form == (kFromHeader | kSdata4) && count <= in.left() / 8 ? in.at() : kNone;
        return true;
    }
    bool find_header() {
        if (header_ == kNone) return false;
        if (header_at(header_, header_)) return true;
        uint32_t word = 0;
        for (uint64_t at = header_ + 1; at < header_end_ && image_.read(at, word); ++at)
            if (word == kUsualHeader && (header_at(at, header_) || header_at(at, at))) return true;
        return false;
    }

    bool read_named() {
        uint64_t entries = 0, stopped = frame_;
        // Without an entry of length 0 at its end .eh_frame is as long as the header has functions.
        if (!walk(frame_, limit_of(frame_), found_, entries, stopped) && (count_ == 0 || entries < count_)) return damaged(error_, why_, stopped);
        read_table();
        return true;
    }

    // The entries that the table names and nobody has read yet. An end in the middle of .eh_frame, which the files of the C library can bring in, does not end
    // it for the unwinder of a title: that one reads the table.
    void read_table() {
        const size_t walked = found_.size();
        for (uint64_t i = 0; table_ != kNone && i < count_; ++i) {
            int32_t entry[2] = {};                         // the function and its entry, sorted by function
            image_.read(table_ + 8 * i, entry);
            const uint64_t begin = zero_ + static_cast<uint64_t>(int64_t{entry[0]}), at = zero_ + static_cast<uint64_t>(int64_t{entry[1]});
            const auto last = found_.begin() + static_cast<std::ptrdiff_t>(walked);
            const auto known = std::lower_bound(found_.begin(), last, at, [](const Described& f, uint64_t v) { return f.at < v; });
            if (known != last && known->at == at) continue;
            Described f;
            const Record r = record_at(at, limit_of(at));
            if (r.kind == Record::Function && read_function(r, f) && f.begin == begin && begin != kNone) found_.push_back(f);
        }
    }

    // Everything in the read-only segments that reads as .eh_frame, from a shared entry to an end. What begins like it and does not reach an end is damaged.
    bool search() {
        for (const Section& s : image_.sections) {
            if (s.write) continue;
            const uint64_t end = std::min<uint64_t>(s.rva + s.size, image_.memory.size());
            for (uint64_t at = (s.rva + 3) & ~uint64_t(3); at < end && end - at >= 4 + kSmallestCommon;) {
                uint32_t head[2] = {};                     // the length, and 0; or that the length is a longer number
                image_.read(at, head);
                uint64_t entries = 0, stopped = at;
                std::vector<Described> list;
                Common shared;
                bool whole = false;
                if ((head[0] == kLongLength || (head[1] == 0 && head[0] >= kSmallestCommon && head[0] <= kLargestCommon)) && read_common(at, shared))
                    whole = walk(at, limit_of(at), list, entries, stopped);
                if (list.empty()) { at += 4; continue; }
                if (!whole) return damaged(error_, why_, stopped);
                found_.insert(found_.end(), list.begin(), list.end());
                at = (stopped + 3) & ~uint64_t(3);
            }
        }
        if (header_ == kNone) return true;
        if (found_.empty()) return damaged(error_, "the header of the unwind data leads to no .eh_frame, and nothing in the image reads as one", header_);
        zero_ = table_ = header_;                          // it may be the table alone
        count_ = (header_end_ - header_) / 8;
        read_table();
        return true;
    }

    // ---- what the rest of the tool gets
    // One function per start, and none runs into the next. Functions that the linker found to be the same have an entry each, and one it dropped can have an
    // entry left that says that it starts at the image's first byte: of several with one start the longest counts that ends before the next start.
    void arrange() {
        const auto less = [](const Described& a, const Described& b) {
            if (a.begin != b.begin) return a.begin < b.begin;
            if (a.end != b.end) return a.end < b.end;
            return a.data_area > b.data_area;              // the one without a table (kNone) first
        };
        std::sort(found_.begin(), found_.end(), less);
        for (size_t i = 0, after = 0; i < found_.size(); i = after) {
            for (after = i + 1; after < found_.size() && found_[after].begin == found_[i].begin;) ++after;
            const uint64_t next = after < found_.size() ? found_[after].begin : kNone;
            size_t best = i;
            for (size_t k = i + 1; k < after; ++k) if (found_[k].end <= next) best = k;
            const Described& f = found_[best];
            UnwindFunction u;
            u.extent = {f.begin, std::min(f.end, next)};
            u.handler_data = f.data_area;
            image_.unwind.push_back(u);
            kept_.push_back(f);
        }
    }

    bool in_a_function(uint64_t rva) const {
        const auto& list = image_.unwind;
        const auto it = std::upper_bound(list.begin(), list.end(), rva, [](uint64_t v, const UnwindFunction& u) { return v < u.extent.begin; });
        return it != list.begin() && rva < std::prev(it)->extent.end;
    }

    // The table that the routines of C++, C and their kin read: what landing pads count from; how the types are written; then for ranges of calls, in one form
    // for all numbers, where it starts, how long it is, its landing pad (0: none) and what to do there.
    bool landing_pads(const Described& f) {
        const auto wrong = [&](const char* what) { return damaged(error_, what, f.begin); };
        const Section* s = image_.section_of(f.data_area);
        DwarfReader in(image_, f.data_area, s ? s->rva + s->size : 0);
        const uint8_t from_form = in.number<uint8_t>();
        uint64_t from = f.begin;
        if (from_form != kOmitted) {
            from = in.address(from_form);
            if (from == kNone) from = 0 - image_.preferred_base;                            // the landing pads are addresses
        }
        if (in.number<uint8_t>() != kOmitted) in.uleb();
        const uint8_t form = in.number<uint8_t>();
        const uint64_t bytes = in.uleb();
        if (!in.good() || bytes > in.left()) return wrong("the table of landing pads of a function is damaged; the function");
        DwarfReader calls(image_, in.at(), in.at() + bytes);
        while (calls.left() != 0) {
            calls.value(form);
            calls.value(form);
            const uint64_t pad = calls.value(form);
            calls.uleb();
            if (!calls.good()) break;
            if (pad == 0) continue;
            const uint64_t rva = from + pad;
            const bool own = rva >= f.begin && rva < f.end;
            if ((from_form == kOmitted && !own) || !in_a_function(rva)) return wrong("a landing pad is outside its function, which is");
            image_.resume_points.push_back({rva, ResumePoint::LandingPad});
        }
        return calls.good() || wrong("the table of landing pads of a function is damaged; the function");
    }

    Image& image_;
    const uint64_t header_, header_end_;                   // what PT_GNU_EH_FRAME names; kNone: nothing
    std::string& error_;
    const char* why_ = "";
    std::map<uint64_t, Common> commons_;
    std::vector<Described> found_, kept_;
    // of the header that was found
    uint64_t frame_ = kNone, count_ = 0, zero_ = 0, table_ = kNone;
};

}  // namespace

bool read_eh_frame(Image& image, uint64_t eh_frame_hdr_rva, uint64_t eh_frame_hdr_bytes, std::string& error) {
    image.unwind.clear();
    image.resume_points.clear();
    if (eh_frame_hdr_rva != kNone && !image.inside(eh_frame_hdr_rva, eh_frame_hdr_bytes))
        return damaged(error, "the header of the unwind data is outside the image", eh_frame_hdr_rva);
    return Reader(image, eh_frame_hdr_rva, eh_frame_hdr_bytes, error).run();
}

}  // namespace nue::x64recomp
