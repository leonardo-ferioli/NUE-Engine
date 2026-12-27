// Four megabytes of code: how long the tool takes for them, and that nothing of a large program is lost. The numbers of functions, tables and places are those that the generator
// counted.
#include "analysis/program.hpp"

#include <chrono>

using namespace analysis_test;

namespace {
constexpr uint32_t kCode = 0x00011000, kData = 0x00800000, kSize = 4 << 20;

struct Generator {
    std::vector<uint8_t> out, data;
    struct Fix { size_t at; size_t function; };                                 // a relative call of a function whose address is not known yet
    std::vector<Fix> fixes;
    std::vector<uint32_t> functions;                                            // that are called, in order
    std::vector<uint32_t> methods, lost;                                        // that only a vtable names; that nothing names
    size_t tables = 0, aborts = 0;
    uint32_t abort_at = 0;
    uint64_t random = 1;

    uint32_t here() const { return kCode + uint32_t(out.size()); }
    uint32_t next(uint32_t below) { random = random * 6364136223846793005u + 1442695040888963407u; return uint32_t(random >> 33) % below; }
    void raw(std::initializer_list<int> bytes) { for (const int b : bytes) out.push_back(uint8_t(b)); }
    void word(uint32_t v) { for (int n = 0; n < 4; ++n) out.push_back(uint8_t(v >> 8 * n)); }
    void align() { while (here() % 16) out.push_back(0xCC); }
    void relative(uint32_t to) { word(to - here() - 4); }
    void call_later(size_t function) { raw({0xE8}); fixes.push_back({out.size(), function}); word(0); }

    void block() {
        raw({0x8B, 0x45, 0x08, 0x03, 0x46, int(4 * next(24))});                 // mov eax, [ebp + 8]; add eax, [esi + n]
        raw({0x69, 0xC0}); word(next(1u << 30));                                // imul eax, eax, n
        raw({0x89, 0x45, 0xF8, 0x3D}); word(next(1u << 30));                    // mov [ebp - 8], eax; cmp eax, n
        raw({0x7E, 0x07, 0x8B, 0xCE, 0x33, 0x45, 0xFC, 0x8B, 0xF8});            // jle over; mov ecx, esi; xor eax, [ebp - 4]; mov edi, eax
        raw({0xD9, 0x46, 0x10, 0xD8, 0x4E, 0x14, 0xD9, 0x5E, 0x18});            // fld [esi + 16]; fmul [esi + 20]; fstp [esi + 24]
    }
    // switch of eight cases, each a block of its own; the table stands behind the function.
    void choose(std::vector<std::pair<size_t, std::vector<uint32_t>>>& behind) {
        raw({0x8B, 0x45, 0x08, 0x83, 0xF8, 0x07, 0x0F, 0x87});                  // mov eax, [ebp + 8]; cmp eax, 7; ja end
        const size_t end = out.size();
        word(0);
        raw({0xFF, 0x24, 0x85});
        const size_t table = out.size();
        word(0);
        std::vector<uint32_t> cases;
        std::vector<size_t> leaves;
        for (int n = 0; n < 8; ++n) {
            cases.push_back(here());
            block();
            raw({0xE9});
            leaves.push_back(out.size());
            word(0);
        }
        leaves.push_back(end);
        for (const size_t at : leaves) patch(at, here() - (kCode + uint32_t(at) + 4));
        behind.emplace_back(table, cases);
        ++tables;
    }
    void patch(size_t at, uint32_t v) { for (int n = 0; n < 4; ++n) out[at + size_t(n)] = uint8_t(v >> 8 * n); }

    void function(size_t number) {
        std::vector<std::pair<size_t, std::vector<uint32_t>>> behind;
        raw({0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x20, 0x56, 0x57, 0x8B, 0xF1});      // push ebp; mov ebp, esp; sub esp, 32; push esi; push edi; mov esi, ecx
        for (uint32_t n = 0, blocks = 1 + next(12); n < blocks; ++n) {
            block();
            if (next(3) == 0) call_later(next(uint32_t(number + 200)));
        }
        call_later(number);                                                     // the next one, so that each is reached
        if (next(4) == 0) choose(behind);
        if (next(10) == 0) {                                                    // test eax, eax; je over; push 5; call abort
            raw({0x85, 0xC0, 0x74, 0x07, 0x6A, 0x05, 0xE8});
            relative(abort_at);
            ++aborts;
        }
        raw({0x5F, 0x5E, 0x8B, 0xE5, 0x5D, 0xC2, 0x04, 0x00});                  // pop edi; pop esi; mov esp, ebp; pop ebp; ret 4
        while (!behind.empty() && here() % 4) raw({0x90});
        for (const auto& [at, cases] : behind) {
            patch(at, here());
            for (const uint32_t c : cases) word(c);
        }
        align();
    }

    void run() {
        call_later(0);                                                          // the entry point
        raw({0xC3});
        align();
        abort_at = here();
        raw({0xFF, 0x15});                                                      // call [exit]
        word(kData);
        align();
        while (out.size() < kSize) {
            const uint32_t kind = next(16);
            const uint32_t at = here();
            if (kind == 0) methods.push_back(at);
            else if (kind == 1) lost.push_back(at);
            else functions.push_back(at);
            function(functions.size());
        }
        for (const Fix& f : fixes) patch(f.at, functions[f.function < functions.size() ? f.function : 0] - (kCode + uint32_t(f.at) + 4));
        const auto put = [&](uint32_t v) { for (int n = 0; n < 4; ++n) data.push_back(uint8_t(v >> 8 * n)); };
        put(0);
        for (size_t n = 0; n < methods.size(); ++n) {                           // vtables of eight; the last one may have a single entry
            if (n % 8 == 0) for (int k = 0; k < 6; ++k) put(uint32_t(0x3F800000) + next(1000));
            put(methods[n]);
        }
        for (int n = 0; n < 200000; ++n) put(next(1u << 28));                   // numbers. A few thousand look like addresses
    }
};
}  // namespace

TEST_CASE(four_megabytes) {
    Generator g;
    g.run();
    Unit unit;
    unit.program.name = "large";
    unit.program.entry = kCode;
    unit.program.sections.push_back({".text", kCode, uint32_t(g.out.size()), true, false, g.out});
    unit.program.sections.push_back({".data", kData, uint32_t(g.data.size()), false, true, g.data});
    unit.program.imports.push_back({kData, "test:exit", false, false});
    unit.decoder = std::make_unique<Decoder>(unit.program);
    const auto begin = std::chrono::steady_clock::now();
    find_functions(unit);
    const auto found = std::chrono::steady_clock::now();
    size_t text = 0;
    for (const auto& [address, f] : unit.functions) text += translate(unit, f).size();
    const std::chrono::duration<double> analysis = found - begin, translation = std::chrono::steady_clock::now() - found;
    std::printf("  %u bytes of code: %.2f seconds to find the functions, %.2f to write %zu bytes of C++\n  %s\n", unsigned(g.out.size()), analysis.count(), translation.count(), text, summary(unit).c_str());
    CHECK((analysis + translation).count() < 60);

    size_t missing = 0, wrong = 0;
    const auto is = [&](uint32_t address, Start start) {
        const Function* f = unit.function_at(address);
        if (!f) ++missing;
        else if (f->start != start) ++wrong;
    };
    for (const uint32_t f : g.functions) is(f, Start::Called);
    CHECK_EQ(missing, size_t(0));
    CHECK_EQ(wrong, size_t(0));
    missing = wrong = 0;
    for (const uint32_t f : g.methods) if (!unit.function_at(f)) ++missing;
    CHECK_EQ(missing, size_t(0));
    for (const uint32_t f : g.lost) if (!unit.function_at(f)) ++missing;
    CHECK_EQ(missing, size_t(0));
    // The rest are places that numbers in the data named by chance, in the middle of functions: they cut none, and are few.
    size_t strong = 0;
    for (const auto& [address, f] : unit.functions) strong += is_strong(f.start);
    CHECK_EQ(strong, g.functions.size() + 2);                                    // the entry point and abort()
    CHECK(unit.functions.size() < strong + g.methods.size() + g.lost.size() + 500);
    CHECK_EQ(unit.jump_tables.size(), g.tables);
    size_t entries = 0, unproven = 0;
    for (const auto& [at, t] : unit.jump_tables) { entries += t.targets.size(); unproven += !t.bounded; }
    CHECK_EQ(entries, g.tables * 8);
    CHECK_EQ(unproven, size_t(0));
    CHECK(unit.no_return == std::set<uint32_t>{g.abort_at});
    CHECK(unit.problems.empty());
    CHECK(g.tables > 1000 && g.aborts > 300 && g.lost.size() > 300 && g.methods.size() > 300);
}

TEST_MAIN_BEGIN
    RUN(four_megabytes);
TEST_MAIN_END
