// The arithmetic of the ARMv6 a second time, for the tests: it reads the text of an instruction, as an assembler has it, and works out each lane by itself in wide numbers,
// as ARM's pseudocode does. It shares nothing with media.h, which works on the whole word at once, nor with the decoder. cases.inc and inputs() are what it is asked.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace media_test {

struct State {
    uint32_t r[4] = {};
    uint32_t q = 0, ge = 0;
    bool z = false;                                                             // the one flag that a condition of cases.inc asks for
};
inline bool operator==(const State& a, const State& b) { return !std::memcmp(a.r, b.r, sizeof a.r) && a.q == b.q && a.ge == b.ge; }

struct Row { bool thumb; uint32_t word; const char* text; };
inline constexpr Row kCases[] = {
#include "cases.inc"
};

class Line {
public:
    explicit Line(const std::string& text) {                                    // "uxtab16ne r0, r1, r2, ror #8"
        size_t at = text.find(' ');
        name_ = text.substr(0, at);
        while (at != std::string::npos) {
            const size_t begin = at + 1, end = text.find(',', begin);
            operand(text.substr(begin, end == std::string::npos ? end : end - begin));
            at = end == std::string::npos ? end : end + 1;
        }
        if (!arithmetic() && name_.size() > 2) {
            const std::string whole = name_;
            condition_ = name_.substr(name_.size() - 2);
            name_.resize(name_.size() - 2);
            if (!arithmetic() || (condition_ != "eq" && condition_ != "ne" && condition_ != "gt")) { name_ = whole; condition_.clear(); }
        }
    }
    // Is it one of those that run() knows? The others are about memory and the processor's state.
    bool arithmetic() const { State s; return !registers_.empty() && registers_ok() && compute(s); }
    void run(State& s) const {
        if (condition_ == "eq" ? !s.z : condition_ == "ne" || condition_ == "gt" ? s.z : false) return;
        compute(s);
    }

private:
    void operand(const std::string& t) {
        if (t[0] == '#') number_ = std::atoi(t.c_str() + 1);
        else if (t[0] == 'r' && t[1] >= '0' && t[1] <= '9') registers_.push_back(std::atoi(t.c_str() + 1));
        else if (t.size() > 5 && t[3] == ' ' && t[4] == '#') { shift_ = t.substr(0, 3); amount_ = std::atoi(t.c_str() + 5); }
        else registers_.push_back(99);
    }
    bool registers_ok() const { for (const int n : registers_) if (n > 3) return false; return true; }
    static bool ends(const std::string& s, const char* with) { const size_t n = std::strlen(with); return s.size() >= n && s.compare(s.size() - n, n, with) == 0; }

    // ---- lanes
    static int64_t lane(uint32_t v, int k, int bits, bool is_signed) {
        int64_t x = int64_t(uint64_t(v) >> (k * bits)) % (int64_t(1) << bits);
        if (is_signed && x >= int64_t(1) << (bits - 1)) x -= int64_t(1) << bits;
        return x;
    }
    static uint32_t placed(int64_t v, int k, int bits) { return uint32_t((uint64_t(v) & ((uint64_t(1) << bits) - 1)) << (k * bits)); }
    static int64_t clamped(int64_t v, int64_t low, int64_t high, bool* hit = nullptr) {
        const int64_t r = v < low ? low : v > high ? high : v;
        if (hit && r != v) *hit = true;
        return r;
    }
    static int64_t divided(int64_t v, int64_t by) { return v >= 0 ? v / by : -((-v + by - 1) / by); }         // rounded down
    static int64_t whole(uint32_t v) { return lane(v, 0, 32, true); }
    uint32_t turned(uint32_t v) const {                                         // byte by byte: amount is 0, 8, 16 or 24
        uint32_t out = 0;
        for (int k = 0; k < 4; ++k) out |= placed(lane(v, (k + amount_ / 8) % 4, 8, false), k, 8);
        return out;
    }
    uint32_t shifted(uint32_t v) const {
        if (shift_ == "lsl") return uint32_t(uint64_t(v) * (uint64_t(1) << amount_) % (uint64_t(1) << 32));
        if (shift_ == "asr") return uint32_t(divided(whole(v), int64_t(1) << amount_));
        return v;
    }

    bool parallel(State& s) const {
        static constexpr const char* kKinds[] = {"s", "q", "sh", "u", "uq", "uh"};
        for (const std::string kind : kKinds) {
            for (const std::string what : {"add16", "asx", "sax", "sub16", "add8", "sub8"}) {
                if (name_ != kind + what) continue;
                const bool sign = kind[0] != 'u', crossed = what == "asx" || what == "sax";
                const int bits = ends(what, "8") ? 8 : 16;
                const uint32_t n = s.r[registers_[1]], m = s.r[registers_[2]];
                uint32_t out = 0, ge = 0;
                for (int k = 0; k < 32 / bits; ++k) {
                    const bool adds = crossed ? (k == 1) == (what == "asx") : what[0] == 'a';
                    const int64_t a = lane(n, k, bits, sign), b = lane(m, crossed ? 1 - k : k, bits, sign), exact = adds ? a + b : a - b, size = int64_t(1) << bits;
                    int64_t r = exact;
                    if (kind == "q") r = clamped(exact, -size / 2, size / 2 - 1);
                    if (kind == "uq") r = clamped(exact, 0, size - 1);
                    if (ends(kind, "h")) r = divided(exact, 2);
                    out |= placed(r, k, bits);
                    if (!sign && adds ? exact >= size : exact >= 0) ge |= (bits == 8 ? 1u : 3u) << (bits == 8 ? k : 2 * k);
                }
                s.r[registers_[0]] = out;
                if (kind.size() == 1 && kind != "q") s.ge = ge;
                return true;
            }
        }
        return false;
    }
    bool extends(State& s) const {                                              // s or u, "xt", perhaps a, b or h, perhaps 16
        if (name_.size() < 4 || name_.compare(1, 2, "xt") != 0 || (name_[0] != 's' && name_[0] != 'u')) return false;
        const bool adds = name_[3] == 'a';
        const std::string size = name_.substr(adds ? 4 : 3);
        if (size != "b" && size != "h" && size != "b16") return false;
        const uint32_t m = turned(s.r[registers_.back()]), n = adds ? s.r[registers_[1]] : 0;
        const bool sign = name_[0] == 's';
        if (size == "b16") {
            uint32_t out = 0;
            for (int k = 0; k < 2; ++k) out |= placed(lane(n, k, 16, false) + lane(m, 2 * k, 8, sign), k, 16);
            s.r[registers_[0]] = out;
        } else s.r[registers_[0]] = uint32_t(uint64_t(int64_t(n) + lane(m, 0, size == "b" ? 8 : 16, sign)));
        return true;
    }
    bool saturates(State& s) const {
        if (name_ != "ssat" && name_ != "usat" && name_ != "ssat16" && name_ != "usat16") return false;
        const bool sign = name_[0] == 's', halves = ends(name_, "16");
        const int64_t low = sign ? -(int64_t(1) << (number_ - 1)) : 0, high = (int64_t(1) << (sign ? number_ - 1 : number_)) - 1;
        const uint32_t v = shifted(s.r[registers_[1]]);
        bool hit = false;
        if (halves) s.r[registers_[0]] = placed(clamped(lane(v, 0, 16, true), low, high, &hit), 0, 16) | placed(clamped(lane(v, 1, 16, true), low, high, &hit), 1, 16);
        else s.r[registers_[0]] = uint32_t(clamped(whole(v), low, high, &hit));
        if (hit) s.q = 1;
        return true;
    }
    bool multiplies(State& s) const {
        const bool crossed = name_.back() == 'x';
        const std::string name = crossed ? name_.substr(0, name_.size() - 1) : name_;
        const bool wide = name == "smlald" || name == "smlsld", less = name == "smlsd" || name == "smusd" || name == "smlsld";
        if (!wide && name != "smlad" && name != "smuad" && name != "smlsd" && name != "smusd") return false;
        const uint32_t n = s.r[registers_[wide ? 2 : 1]], m = s.r[registers_[wide ? 3 : 2]];
        int64_t products[2];
        for (int k = 0; k < 2; ++k) products[k] = lane(n, k, 16, true) * lane(m, crossed ? 1 - k : k, 16, true);
        const int64_t sum = less ? products[0] - products[1] : products[0] + products[1];
        if (wide) {                                                             // in two halves, with the carry by hand
            uint32_t &low = s.r[registers_[0]], &high = s.r[registers_[1]];
            const uint64_t lower = uint64_t(low) + uint32_t(uint64_t(sum));
            low = uint32_t(lower);
            high = uint32_t(high + uint32_t(uint64_t(sum) >> 32) + (lower >> 32));
            return true;
        }
        const int64_t all = sum + (registers_.size() > 3 ? whole(s.r[registers_[3]]) : 0);
        s.r[registers_[0]] = uint32_t(uint64_t(all));
        if (all != whole(uint32_t(uint64_t(all)))) s.q = 1;
        return true;
    }
    bool keeps_upper_half(State& s) const {
        const bool rounds = name_.back() == 'r';
        const std::string name = rounds ? name_.substr(0, name_.size() - 1) : name_;
        if (name != "smmul" && name != "smmla" && name != "smmls") return false;
        const int64_t product = whole(s.r[registers_[1]]) * whole(s.r[registers_[2]]), more = rounds ? int64_t(1) << 31 : 0;
        // what is added has nothing in the lower half, so it can wait until that is gone
        const int64_t upper = divided((name == "smmls" ? -product : product) + more, int64_t(1) << 32);
        s.r[registers_[0]] = uint32_t(uint64_t(upper + (registers_.size() > 3 ? whole(s.r[registers_[3]]) : 0)));
        return true;
    }

    bool compute(State& s) const {
        if (parallel(s) || extends(s) || saturates(s) || multiplies(s) || keeps_upper_half(s)) return true;
        const auto a = [&](size_t k) { return s.r[registers_[k]]; };
        uint32_t& out = s.r[registers_[0]];
        const auto bytes = [&](uint32_t v, int b0, int b1, int b2, int b3) {
            const int from[] = {b0, b1, b2, b3};
            uint32_t r = 0;
            for (int k = 0; k < 4; ++k) r |= placed(lane(v, from[k], 8, false), k, 8);
            return r;
        };
        if (name_ == "rev") { out = bytes(a(1), 3, 2, 1, 0); return true; }
        if (name_ == "rev16") { out = bytes(a(1), 1, 0, 3, 2); return true; }
        if (name_ == "revsh") { out = uint32_t(uint64_t(lane(bytes(a(1), 1, 0, 1, 0), 0, 16, true))); return true; }
        if (name_ == "pkhbt") { out = placed(lane(a(1), 0, 16, false), 0, 16) | placed(lane(shifted(a(2)), 1, 16, false), 1, 16); return true; }
        if (name_ == "pkhtb") { out = placed(lane(a(1), 1, 16, false), 1, 16) | placed(lane(shifted(a(2)), 0, 16, false), 0, 16); return true; }
        if (name_ == "sel") {
            uint32_t r = 0;
            for (int k = 0; k < 4; ++k) r |= placed(lane(a(s.ge >> k & 1 ? 1 : 2), k, 8, false), k, 8);
            out = r;
            return true;
        }
        if (name_ == "usad8" || name_ == "usada8") {
            int64_t sum = name_ == "usada8" ? int64_t(a(3)) : 0;
            for (int k = 0; k < 4; ++k) sum += std::llabs(lane(a(1), k, 8, false) - lane(a(2), k, 8, false));
            out = uint32_t(uint64_t(sum));
            return true;
        }
        if (name_ == "umaal") {                                                 // a product as at school, bit by bit
            uint64_t sum = uint64_t(a(0)) + a(1);
            for (int k = 0; k < 32; ++k) if (a(3) >> k & 1) sum += uint64_t(a(2)) << k;
            s.r[registers_[0]] = uint32_t(sum);
            s.r[registers_[1]] = uint32_t(sum >> 32);
            return true;
        }
        return false;
    }

    std::string name_, condition_, shift_;
    std::vector<int> registers_;
    int number_ = 0, amount_ = 0;
};

// Every pair and every three of the edges, with something in the fourth register, and a thousand of anything.
inline const std::vector<State>& inputs() {
    static const std::vector<State> all = [] {
        static constexpr uint32_t kEdges[] = {0, 1, 0x7F, 0x80, 0xFF, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x00FF00FF, 0x80008000, 0x7F807F80};
        constexpr uint32_t n = uint32_t(std::size(kEdges));
        std::vector<State> out;
        for (uint32_t i = 0; i < n; ++i)
            for (uint32_t j = 0; j < n; ++j)
                for (uint32_t k = 0; k < n; ++k)
                    out.push_back({{kEdges[(i + 3 * j + 5 * k + 1) % n], kEdges[i], kEdges[j], kEdges[k]}, k & 1, (i + j + k) & 15, bool((i ^ j) & 1)});
        uint64_t x = 0x9E3779B97F4A7C15ull;
        const auto next = [&] { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return uint32_t(x >> 16); };
        for (uint32_t k = 0; k < 1000; ++k) {
            State s;
            for (uint32_t& r : s.r) r = next();
            s.q = k & 1;
            s.ge = next() & 15;
            s.z = next() & 1;
            out.push_back(s);
        }
        return out;
    }();
    return all;
}

// How many of the inputs an instruction gets wrong; the first of them is printed. `run` changes a State as the instruction would.
template <class Run> int wrong(const char* text, Run&& run) {
    const Line line(text);
    int count = 0;
    for (const State& in : inputs()) {
        State want = in, got = in;
        line.run(want);
        run(got);
        if (got == want) continue;
        if (!count++) {
            const auto show = [](const char* what, const State& s) { std::printf("    %s %08x %08x %08x %08x  q %u  ge %x\n", what, s.r[0], s.r[1], s.r[2], s.r[3], s.q, s.ge); };
            std::printf("  %s\n", text);
            show("in  ", in);
            show("got ", got);
            show("want", want);
        }
    }
    return count;
}

}  // namespace media_test
