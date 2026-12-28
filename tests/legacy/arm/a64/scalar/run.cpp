// The functions of cases.inc: each is run with 16 states of the processor, and what it leaves has to be what the model in Python says.
#include "a64/scalar/run.hpp"

using namespace a64_cases;
using namespace a64_run;

static bool in_group(const Case& c, const std::string& group) {
    return group == (std::strcmp(c.name, "sequence") == 0 ? "sequences" : c.kind == Plain ? "scalar" : "memory");
}
static std::string text(const State& s) {
    std::string out;
    char part[64];
    for (const uint64_t x : s.x) { std::snprintf(part, sizeof part, " %llx", static_cast<unsigned long long>(x)); out += part; }
    std::snprintf(part, sizeof part, " sp %llx nzcv %llx v", static_cast<unsigned long long>(s.sp), static_cast<unsigned long long>(s.nzcv));
    out += part;
    for (uint32_t i = 0; i < 8; i += 2) { std::snprintf(part, sizeof part, " %llx:%llx", static_cast<unsigned long long>(s.v[i + 1]), static_cast<unsigned long long>(s.v[i])); out += part; }
    return out;
}
static State recompiled(Guest& g, A64Function f, uint32_t index, uint32_t turn, uint64_t* memory) {
    State s = start(index, turn);
    A64Context& c = g.c;
    for (uint32_t i = 0; i < 31; ++i) c.x[i] = 0xBAD0000000000000 + i;
    std::memcpy(c.x, s.x, sizeof s.x);
    std::memcpy(c.v, s.v, sizeof s.v);
    std::memcpy(memory, s.memory, sizeof s.memory);
    c.x[31] = s.sp;
    a64_set_flags(c, uint32_t(s.nzcv));
    c.exclusive_bytes = 0;
    f(c);
    std::memcpy(s.x, c.x, sizeof s.x);
    std::memcpy(s.v, c.v, sizeof s.v);
    std::memcpy(s.memory, memory, sizeof s.memory);
    s.sp = c.x[31];
    s.nzcv = a64_flags(c);
    for (uint32_t i = 8; i < 31; ++i) if (c.x[i] != 0xBAD0000000000000 + i) s.sp = i;        // a register that no word names
    return s;
}

static void run_cases(Guest& g, const std::string& group) {
    g.place(kImage);
    uint64_t* const memory = reinterpret_cast<uint64_t*>(map_at(kWindow, 0x1000));
    CHECK(memory != nullptr);
    if (!memory) return;
    uint32_t offset = kFirst, ran = 0, wrong = 0;
    for (uint32_t index = 0; index < kCaseCount; ++index) {
        const Case& what = kCases[index];
        const uint32_t count = word_count(what);
        const uint64_t address = kImage + offset;
        offset += count * 4;
        if (!in_group(what, group)) continue;
        ++ran;
        const A64Function f = g.code.find(address);
        uint64_t total = 0;
        if (f) for (uint32_t turn = 0; turn < kInputs; ++turn) total = total * 0x9E3779B97F4A7C15ull + recompiled(g, f, index, turn, memory).hash();
        CHECK(f && total == what.hash);
        if ((f && total == what.hash) || ++wrong > 12) continue;
        std::printf("case %u, %s:", index, what.name);
        for (uint32_t i = 0; i < count; ++i) std::printf(" %08x", what.words[i]);
        std::printf("%s\n", f ? "" : " has no function");
        if (f) for (uint32_t turn = 0; turn < kInputs; ++turn) {                             // beside make_cases.py --show <case>
            const State s = recompiled(g, f, index, turn, memory);
            std::printf("  %u: %016llx x%s\n", turn, static_cast<unsigned long long>(s.hash()), text(s).c_str());
        }
    }
    std::printf("%u functions, %u wrong\n", ran, wrong);
    CHECK(ran > 100);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const std::string name = argv[2];
    try {
        if (name == "native") CHECK(on_this_processor(argv[1]));
        else if (name == "scalar" || name == "memory" || name == "sequences") {
            static Guest g(argv[1]);
            run_cases(g, name);
        } else hand_written(argv[1], name);
    } catch (const Stopped& s) {
        std::printf("the guest stopped: %s %llx (%llx)\n", a64_stop_name(s.why), static_cast<unsigned long long>(s.address), static_cast<unsigned long long>(s.what));
        return 1;
    } catch (const std::exception& e) { return std::printf("%s\n", e.what()), 1; }
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
