#include "a32/single_step/cases.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace single_step {
namespace {

// A case as SingleStepTests has it: its size; two states with a size and a mark each, of 40 words; the transfers; the instruction. All in bytes, little-endian.
constexpr uint32_t kName = 0x53535441, kStateWords = 40, kTransferWords = 6;

struct Reader {
    std::vector<uint32_t> words;
    size_t at = 0;
    bool ok = true;
    uint32_t next() { if (at >= words.size()) { ok = false; return 0; } return words[at++]; }
    void expect(uint32_t v) { ok = next() == v && ok; }
};
void state(Reader& r, uint32_t mark, arm_suite::State& s) {
    r.expect(8 + kStateWords * 4);
    r.expect(mark);
    uint32_t words[kStateWords];
    for (uint32_t& w : words) w = r.next();                                     // behind the registers: the pipeline and the kind of the next fetch
    std::memcpy(&s, words, sizeof s);
    s.r[15] -= arm_suite::thumb(s) ? 4 : 8;                                     // recorded as the processor reads it
}

}  // namespace

bool read(const char* path, Cases& cases) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    Reader r;
    r.words.resize(bytes.size() / 4);
    if (!r.words.empty()) std::memcpy(r.words.data(), bytes.data(), r.words.size() * 4);
    r.expect(kName);
    const uint32_t files = r.next();
    for (uint32_t f = 0; r.ok && f < files; ++f) {
        char name[33] = {};
        for (uint32_t n = 0; n < 8; ++n) { const uint32_t w = r.next(); std::memcpy(name + 4 * n, &w, 4); }
        cases.files.push_back(name);
        const uint32_t count = r.next();
        r.next();
        for (uint32_t n = 0; r.ok && n < count; ++n) {
            Case c;
            c.file = f;
            c.number = n;
            const size_t start = r.at, size = r.next();
            state(r, 1, c.before);
            state(r, 2, c.after);
            r.next();
            r.expect(3);
            const uint32_t transfers = r.next();
            for (uint32_t t = 0; r.ok && t < transfers; ++t) {
                uint32_t w[kTransferWords];
                for (uint32_t& v : w) v = r.next();
                if (w[0]) c.transfers.push_back({w[0], w[1], w[2], w[3], w[4], w[5]});
            }
            r.expect(16);
            r.expect(4);
            c.word = r.next();
            c.address = r.next();
            r.ok = r.ok && r.at == start + size / 4 && c.before.r[15] == c.address;
            cases.all.push_back(std::move(c));
        }
    }
    r.ok = r.ok && r.at == r.words.size() && !cases.all.empty();
    if (!r.ok) std::fprintf(stderr, "%s: not what make_cases.py wrote (word %zu of %zu)\n", path, r.at, r.words.size());
    return r.ok;
}

}  // namespace single_step
