#include "a64/traces/traces.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace traces {
namespace {

struct Header { char magic[8]; uint32_t lists, forms, words, data, recorded, absent, reasons, unused; };
static_assert(sizeof(Header) == 40);

template <class T> bool take(const std::vector<uint8_t>& file, size_t& at, std::vector<T>& to, uint32_t count) {
    const size_t bytes = size_t(count) * sizeof(T);
    if (bytes > file.size() - at) return false;
    to.resize(count);
    if (bytes) std::memcpy(to.data(), file.data() + at, bytes);
    at += bytes;
    return true;
}

U128 number(const uint8_t* from, uint32_t bytes) {
    U128 v = 0;
    std::memcpy(&v, from, bytes);
    return v;
}

// A register that a list goes through: each new element comes in at the top, and everything moves down.
struct Pipe {
    const Traces& t;
    const List& list;
    uint32_t window;
    U128 now;
    Pipe(const Traces& all, uint32_t which, uint32_t start, uint32_t bytes) : t(all), list(all.lists.at(which)), window(bytes), now(number(&all.data.at(list.at + start), bytes)) {}
    void next(uint32_t k) {
        const U128 in = number(&t.data[list.at + k * list.size], list.size);
        const uint32_t bits = 8 * list.size;
        now = now >> bits | in << (8 * window - bits);
    }
};

class Run {
public:
    Run(const Traces& t, const Form& f, const Step& step) : t_(t), f_(f), step_(step), at_(f.results_at) {}
    Tally tally;

    void words(const State& start, bool each_from_the_start) {
        State s = start;
        for (uint32_t k = 0; k < f_.words; ++k) {
            const State before = s;
            step_(f_.words_at + k, s);
            const U128 want = number(&t_.data[at_], f_.each), got = f_.kind == Kind::Integer ? U128(s.x0) : f_.kind == Kind::Flags ? U128(s.nzcv) : s.v[0];
            at_ += f_.each;
            if (got == want) ++tally.right;
            else complain(k, before, got, want);
            if (each_from_the_start) s = start;
            else if (got != want) s.v[0] = want;                                         // one error is one error, not one in every word after it
        }
    }
private:
    void complain(uint32_t k, const State& s, U128 got, U128 want) {
        if (++tally.wrong > 4) return;
        const auto show = [](const char* what, U128 v) { std::printf(" %s %016llx_%016llx", what, static_cast<unsigned long long>(v >> 64), static_cast<unsigned long long>(v)); };
        std::printf("%s, word %u (%08x):", f_.name, k, t_.words[f_.words_at + k]);
        show("v0", s.v[0]);
        show("v1", s.v[1]);
        show("v2", s.v[2]);
        show("v3", s.v[3]);
        show("\n    gave", got);
        show("and should give", want);
        std::printf("\n");
    }
    const Traces& t_;
    const Form& f_;
    const Step& step_;
    size_t at_;
};

}  // namespace

bool read(const std::string& path, Traces& out) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<uint8_t> file{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    Header h;
    const auto bad = [&](const char* why) { std::fprintf(stderr, "ERROR: %s: %s\n", path.c_str(), why); return false; };
    if (!in || file.size() < sizeof h) return bad("no recordings");
    std::memcpy(&h, file.data(), sizeof h);
    if (std::memcmp(h.magic, "NUEVIXL1", 8)) return bad("no file of make_traces.py");
    size_t at = sizeof h;
    if (!take(file, at, out.lists, h.lists) || !take(file, at, out.forms, h.forms) || !take(file, at, out.words, h.words) || !take(file, at, out.data, h.data) || at != file.size() || h.reasons > h.data)
        return bad("it is not whole");
    out.recorded = h.recorded;
    out.absent = h.absent;
    out.reasons.assign(reinterpret_cast<const char*>(out.data.data()), h.reasons);
    const auto inside = [&](uint64_t from, uint64_t bytes) { return from + bytes <= out.data.size(); };
    for (const List& l : out.lists) if (l.size > 8 || !inside(l.at, uint64_t(l.size) * l.count)) return bad("a list lies outside");
    for (const Form& f : out.forms) {
        const auto list = [&](uint32_t which, uint64_t from, uint64_t bytes) { return which < out.lists.size() && from + bytes <= uint64_t(out.lists[which].size) * out.lists[which].count; };
        if (f.name[31] || uint64_t(f.words_at) + f.words > out.words.size() || f.each > 16 || !inside(f.results_at, uint64_t(f.each) * f.words * f.steps)) return bad("a form lies outside");
        if ((f.window != 8 && f.window != 16) || !list(f.n, f.start_n, f.kind >= Kind::Slide ? f.window : 0)) return bad("a form has no first operand");
        if (f.kind == Kind::SlideTwo && !list(f.m, f.start_m, 16)) return bad("a form has no second operand");
        if ((f.kind == Kind::SlideTwo || f.kind == Kind::Insert) && !list(f.d, 0, 16)) return bad("a form has no destination");
        const uint64_t n = out.lists[f.n].count, m = f.kind == Kind::SlideTwo ? out.lists[f.m].count : 1, more = f.kind <= Kind::Flags ? f.operands : 1;
        if (more < 1 || more > 3 || f.steps != n * m * (more > 1 ? n : 1) * (more > 2 ? n : 1)) return bad("a form has another number of steps");
    }
    return true;
}

Tally run(const Traces& t, const Form& f, const Step& step) {
    Run r(t, f, step);
    const List& n = t.lists[f.n];
    if (f.kind <= Kind::Integer) {
        const auto input = [&](uint32_t k) { return number(&t.data[n.at + k * n.size], n.size); };
        const uint32_t second = f.kind != Kind::Integer && f.operands > 1 ? n.count : 1, third = f.kind != Kind::Integer && f.operands > 2 ? n.count : 1;
        for (uint32_t a = 0; a < n.count; ++a)
            for (uint32_t b = 0; b < second; ++b)
                for (uint32_t c = 0; c < third; ++c) r.words(State{{0, input(a), second > 1 ? input(b) : 0, third > 1 ? input(c) : 0}, 0, 0}, true);
        return r.tally;
    }
    const U128 d = f.d == kNoList ? 0 : number(&t.data[t.lists[f.d].at], 16);
    Pipe first(t, f.n, f.start_n, f.window);
    if (f.kind != Kind::SlideTwo) {
        for (uint32_t a = 0; a < n.count; ++a) {
            first.next(a);
            r.words(State{{f.kind == Kind::Insert ? d : f.copy ? first.now : 0, first.now, 0, 0}, 0, 0}, f.kind == Kind::Insert);
        }
        return r.tally;
    }
    Pipe second(t, f.m, f.start_m, 16);                                                 // it goes on from where it was when the first one moves
    for (uint32_t a = 0; a < n.count; ++a) {
        first.next(a);
        for (uint32_t b = 0; b < second.list.count; ++b) {
            second.next(b);
            r.words(State{{d, first.now, second.now, 0}, 0, 0}, false);
        }
    }
    return r.tally;
}

}  // namespace traces
