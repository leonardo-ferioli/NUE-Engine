// The vectors of SingleStepTests/sm83 (MIT) through the interpreter: nue_test_legacy_sm83_vectors <folder with 00.json ... cb ff.json> [cases in each file, 1000 of them if nothing is said]. src/legacy/sm83/ci/suites.sh
// fetches them; without an argument the test is skipped.
//
// A case is a state, one instruction, the state after it, and what the bus did in each machine cycle. They come from another emulator's processor, so they are a second opinion and no measurement of the console. HALT and
// STOP are left out: how long they take is a convention there, and here a matter of the run loop and of the console.
#include "isa/isa.hpp"
#include "nue_legacy/sm83/ops.hpp"
#include "nue_legacy/sm83/run.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace nue::legacy::sm83;

// ---- as much JSON as the files have: numbers, texts without escapes, lists and objects
struct Value {
    enum class Kind { nothing, number, text, list, object } kind = Kind::nothing;
    long number = 0;
    std::string text;
    std::vector<Value> list;                                       // of an object: its values, with `names` beside them
    std::vector<std::string> names;
    const Value* find(const char* name) const {
        for (size_t n = 0; n < names.size(); ++n) if (names[n] == name) return &list[n];
        return nullptr;
    }
};

class Reader {
public:
    Reader(const char* at, const char* end) : at_(at), end_(end) {}
    bool good() const { return good_; }
    // The next one of a list, up to its end.
    bool next(char open, char close) {
        if (first_) { first_ = false; if (!take(open)) return fail(); return peek() != close || !take(close); }
        return take(',') || (!take(close) && fail());
    }
    Value value() {
        Value v;
        const char c = peek();
        if (c == '"') { v.kind = Value::Kind::text; v.text = text(); }
        else if (c == '[' || c == '{') {
            const bool object = c == '{';
            const char close = object ? '}' : ']';
            v.kind = object ? Value::Kind::object : Value::Kind::list;
            ++at_;
            if (!take(close)) do {
                if (object) {
                    v.names.push_back(text());
                    if (!take(':')) fail();
                }
                v.list.push_back(value());
            } while (good_ && take(','));
            if (!v.list.empty() && !take(close)) fail();
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            v.kind = Value::Kind::number;
            char* behind = nullptr;
            v.number = std::strtol(at_, &behind, 10);              // the content ends with a zero
            at_ = behind;
        } else if (end_ - at_ >= 4 && !std::strncmp(at_, "null", 4)) at_ += 4;
        else fail();
        return v;
    }

private:
    char peek() {
        while (at_ < end_ && (*at_ == ' ' || *at_ == '\n' || *at_ == '\r' || *at_ == '\t')) ++at_;
        return at_ < end_ ? *at_ : '\0';
    }
    bool take(char c) { if (peek() != c || at_ == end_) return false; ++at_; return true; }
    bool fail() { good_ = false; at_ = end_; return false; }
    std::string text() {
        if (!take('"')) { fail(); return {}; }
        const char* const from = at_;
        while (at_ < end_ && *at_ != '"') ++at_;
        const std::string out(from, at_);
        if (!take('"')) fail();
        return out;
    }
    const char *at_, *end_;
    bool good_ = true, first_ = true;
};

// ---- 64 KiB of memory without anything else, every access written down
struct Cycle {
    uint8_t kind = 0;                                              // 0 nothing, 1 read, 2 write
    uint16_t address = 0;
    uint8_t value = 0;
    friend bool operator==(const Cycle&, const Cycle&) = default;
};
struct Flat {
    std::vector<uint8_t> memory = std::vector<uint8_t>(0x10000);
    std::vector<Cycle> cycles;
    Context c;
    Flat() {
        c.bus.user = this;
        c.bus.read = [](Context& x, uint16_t a) -> uint8_t { Flat& f = of(x); f.at(x) = {1, a, f.memory[a]}; return f.memory[a]; };
        c.bus.write = [](Context& x, uint16_t a, uint8_t v) { Flat& f = of(x); f.at(x) = {2, a, v}; f.memory[a] = v; };
        c.bus.peek = [](const Context& x, uint16_t a) -> uint8_t { return of(x).memory[a]; };
        c.bus.sync = [](Context&) -> uint64_t { return UINT64_MAX; };
        c.bus.stop = [](Context&) {};
    }
    Flat(const Flat&) = delete;
    Flat& operator=(const Flat&) = delete;
    static Flat& of(const Context& x) { return *static_cast<Flat*>(x.bus.user); }
    Cycle& at(const Context& x) {
        const size_t n = size_t(x.now / x.mcycle);
        if (cycles.size() <= n) cycles.resize(n + 1);
        return cycles[n];
    }
};

struct Named { const char* name; long (*get)(const Context& c); void (*set)(Context& c, long v); };
static const Named kNamed[] = {
    {"a", [](const Context& c) { return long(c.a); }, [](Context& c, long v) { c.a = uint8_t(v); }},
    {"f", [](const Context& c) { return long(c.f); }, [](Context& c, long v) { c.f = uint8_t(v); }},
    {"b", [](const Context& c) { return long(c.b); }, [](Context& c, long v) { c.b = uint8_t(v); }},
    {"c", [](const Context& c) { return long(c.c); }, [](Context& c, long v) { c.c = uint8_t(v); }},
    {"d", [](const Context& c) { return long(c.d); }, [](Context& c, long v) { c.d = uint8_t(v); }},
    {"e", [](const Context& c) { return long(c.e); }, [](Context& c, long v) { c.e = uint8_t(v); }},
    {"h", [](const Context& c) { return long(c.h); }, [](Context& c, long v) { c.h = uint8_t(v); }},
    {"l", [](const Context& c) { return long(c.l); }, [](Context& c, long v) { c.l = uint8_t(v); }},
    {"sp", [](const Context& c) { return long(c.sp); }, [](Context& c, long v) { c.sp = uint16_t(v); }},
    {"pc", [](const Context& c) { return long(c.pc); }, [](Context& c, long v) { c.pc = uint16_t(v); }},
    {"ime", [](const Context& c) { return long(c.ime); }, [](Context& c, long v) { c.ime = uint8_t(v); }},
};

// Empty when the case is as it should be; else what is not.
static std::string run_case(Flat& f, const Value& v) {
    const Value *initial = v.find("initial"), *expected = v.find("final"), *cycles = v.find("cycles");
    if (!initial || !expected || !cycles) return "the file has another form";
    const Value *before = initial->find("ram"), *after = expected->find("ram");
    if (!before || !after) return "the file has another form";
    Context& c = f.c;
    c.now = 0;
    c.ei_delay = c.halted = c.halt_bug = c.locked = c.stopped = 0;
    f.cycles.clear();
    for (const Named& n : kNamed) {
        const Value* x = initial->find(n.name);
        if (!x || x->kind != Value::Kind::number) return std::string("the state has no ") + n.name;
        n.set(c, x->number);
    }
    for (const Value& cell : before->list) if (cell.list.size() == 2) f.memory[uint16_t(cell.list[0].number)] = uint8_t(cell.list[1].number);
    step(c);

    std::string wrong;
    const auto differs = [&](const std::string& what, long is, long should) {
        char text[120];
        std::snprintf(text, sizeof text, "%s%s is %lX, not %lX", wrong.empty() ? "" : "; ", what.c_str(), static_cast<unsigned long>(is), static_cast<unsigned long>(should));
        wrong += text;
    };
    for (const Named& n : kNamed) {
        const Value* x = expected->find(n.name);
        if (!x) return std::string("the result has no ") + n.name;
        if (n.get(c) != x->number) differs(n.name, n.get(c), x->number);
    }
    const Value* const ei = expected->find("ei");                  // only behind an EI: interrupts are let in after the next instruction
    if (long(c.ei_delay) != (ei ? ei->number : 0)) differs("ei", c.ei_delay, ei ? ei->number : 0);
    for (const Value& cell : after->list) {
        if (cell.list.size() != 2) return "the file has another form";
        const uint16_t at = uint16_t(cell.list[0].number);
        if (f.memory[at] != cell.list[1].number) differs("memory", f.memory[at], cell.list[1].number);
    }
    // In a cycle without an access the files tell what lies on the bus from the one before; here it is nothing.
    std::vector<Cycle> bus;
    for (const Value& cycle : cycles->list) {
        if (cycle.list.size() != 3) return "the file has another form";
        const std::string& how = cycle.list[2].text;
        if (how == "---") bus.push_back({});
        else if (how == "r-m") bus.push_back({1, uint16_t(cycle.list[0].number), uint8_t(cycle.list[1].number)});
        else if (how == "-wm") bus.push_back({2, uint16_t(cycle.list[0].number), uint8_t(cycle.list[1].number)});
        else return "the bus does \"" + how + "\"";
    }
    if (c.now % c.mcycle || c.now / c.mcycle != bus.size()) differs("cycles", long(c.now / c.mcycle), long(bus.size()));
    f.cycles.resize(size_t(c.now / c.mcycle));
    for (size_t n = 0; n < bus.size() && n < f.cycles.size(); ++n) if (!(f.cycles[n] == bus[n])) { differs("the bus in cycle " + std::to_string(n), long(f.cycles[n].address), long(bus[n].address)); break; }
    return wrong;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("skipped: no folder with the vectors was named\n"); return 77; }
    const long most = argc > 2 ? std::atol(argv[2]) : 1000;
    Flat flat;
    unsigned long cases = 0, bad = 0;
    unsigned files = 0;
    for (unsigned op = 0; op < 0x200; ++op) {
        const isa::Row row = isa::row(op);
        if (!(row.flags & isa::kExists) || (row.flags & isa::kStops)) continue;
        char name[16];
        std::snprintf(name, sizeof name, op & 0x100 ? "/cb %02x.json" : "/%02x.json", op & 0xFF);
        std::ifstream f(argv[1] + std::string(name), std::ios::binary);
        if (!f) { std::printf("cannot open %s%s\n", argv[1], name); return 1; }
        const std::string content{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        Reader reader(content.data(), content.data() + content.size());
        ++files;
        unsigned here = 0, wrong_here = 0;
        while (long(here) < most && reader.next('[', ']')) {
            const Value v = reader.value();
            if (!reader.good()) break;
            ++here;
            const std::string wrong = run_case(flat, v);
            if (wrong.empty()) continue;
            if (++wrong_here <= 3) {
                const Value* const title = v.find("name");
                std::printf("%s (%s): %s\n", isa::text(op).c_str(), title ? title->text.c_str() : "?", wrong.c_str());
            }
        }
        if (!reader.good()) { std::printf("%s%s is not what this test can read\n", argv[1], name); return 1; }
        if (here == 0) { std::printf("%s%s has no cases\n", argv[1], name); return 1; }
        cases += here;
        bad += wrong_here;
    }
    std::printf("%u files, %lu cases, %lu failures\n", files, cases, bad);
    return bad || files != 498 ? 1 : 0;
}
