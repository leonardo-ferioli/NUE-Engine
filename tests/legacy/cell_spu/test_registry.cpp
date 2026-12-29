// The registry: images told apart by their bytes, relocatable ones found wherever they lie, and what is refused.
#include "nue/core.h"
#include "nue_legacy/cell_spu/runtime.hpp"
#include "nue_test.h"

#include <atomic>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace nue::legacy::cell_spu;

namespace {
// Bytes that look like nothing else: each `seed` its own.
std::vector<uint8_t> noise(uint32_t seed, uint32_t bytes) {
    std::vector<uint8_t> all(bytes);
    uint32_t x = seed * 2654435761u + 1;
    for (uint8_t& b : all) { x ^= x << 13, x ^= x >> 17, x ^= x << 5; b = uint8_t(x >> 11); }
    return all;
}
void function(SPUContext&, uint8_t*) {}

struct Kept {                                                           // the registry keeps what it points to, so nothing of this is ever given back
    std::vector<uint8_t> bytes;
    std::vector<SPUFuncMapping> functions;
    SPUImage image{};
};
struct Make {
    bool relocatable = false, with_bytes = true, with_start = false;
    std::vector<uint32_t> functions = {0};                              // offsets
};
Kept& make(uint32_t seed, uint32_t address, uint32_t size, const Make& how = {}) {
    Kept& k = *new Kept;
    k.bytes = noise(seed, size);
    for (const uint32_t f : how.functions) k.functions.push_back({how.relocatable ? f : address + f, function});
    SPUImage& i = k.image;
    i.version = kSpuCodeVersion, i.name = "test", i.relocatable = how.relocatable, i.address = address, i.size = size, i.hash = code_hash(k.bytes);
    i.bytes = how.with_bytes ? k.bytes.data() : nullptr, i.functions = k.functions.data(), i.function_count = uint32_t(k.functions.size());
    if (how.with_start) i.start = code_hash(std::span(k.bytes).first(16));
    return k;
}
struct Store {
    alignas(128) uint8_t ls[kLocalStore] = {};
    void put(uint32_t address, const Kept& k) { std::memcpy(ls + address, k.bytes.data(), k.bytes.size()); }
};
const SPUImage* at(const Store& s, uint32_t pc, uint32_t* base = nullptr) { return find_image(s.ls, pc, base); }

int errors = 0;
void NUE_CALL count_errors(void*, const nue_log_record* record) { errors += record->level == NUE_LOG_ERROR && std::strcmp(record->tag, "cell_spu") == 0; }
}  // namespace

// The tool writes these numbers on another machine than the one that compares them. The values are those of XXH3 (64 bits, seed 0), computed by a second implementation.
TEST_CASE(hash) {
    std::vector<uint8_t> bytes(5000);
    for (uint32_t n = 0; n < 5000; ++n) bytes[n] = uint8_t(n * 7 + (n >> 8) * 3);
    const std::span<const uint8_t> all(bytes);
    CHECK_EQ(code_hash({}), 0x2D06800538D394C2ull);
    CHECK_EQ(code_hash(all.first(16)), 0x9DA23836ADF2BE1Eull);
    CHECK_EQ(code_hash(all.first(64)), 0x6EFB76FF16F37561ull);
    CHECK_EQ(code_hash(all.first(1000)), 0xD69101D14F157AACull);
    CHECK_EQ(code_hash(all), 0xAEB87A23AB8D8362ull);
}

TEST_CASE(two_at_one_address) {
    for (const bool with_bytes : {true, false}) {
        const uint32_t seed = with_bytes ? 10 : 20;
        const Kept &a = make(seed, 0x3000, 0x400, {.with_bytes = with_bytes}), &b = make(seed + 1, 0x3000, 0x400, {.with_bytes = with_bytes}), &other = make(seed + 2, 0x3000, 0x400);
        add_image(a.image), add_image(b.image);
        auto s = std::make_unique<Store>();
        uint32_t base = 1;
        CHECK(at(*s, 0x3000, &base) == nullptr && base == 0);
        s->put(0x3000, a);
        CHECK(at(*s, 0x3000, &base) == &a.image && base == 0);
        CHECK(at(*s, 0x33FC) == &a.image && at(*s, 0x3401) == nullptr && at(*s, 0x2FFC) == nullptr);
        CHECK(at(*s, 0x43203) == &a.image);                             // cut to an address of code
        s->put(0x3000, b);
        CHECK(at(*s, 0x3000) == &b.image);
        s->put(0x3000, other);
        CHECK(at(*s, 0x3000) == nullptr);
        s->put(0x3000, a);
        s->ls[0x33FF] ^= 1;                                             // the last bit of it
        CHECK(at(*s, 0x3000) == nullptr);
    }
}

TEST_CASE(relocatable) {
    struct Way { bool with_bytes, with_start; } const ways[] = {{true, false}, {false, true}, {false, false}};
    uint32_t seed = 30;
    for (const Way& way : ways) {
        const Kept& k = make(seed++, 0, 0x250, {.relocatable = true, .with_bytes = way.with_bytes, .with_start = way.with_start, .functions = {0, 0x44, 0x24C}});
        add_image(k.image);
        const bool everywhere = way.with_bytes || way.with_start;       // without either, only where a function begins
        for (const uint32_t place : {0x0u, 0x80u, 0x5010u, kLocalStore - 0x250}) {
            auto s = std::make_unique<Store>();
            s->put(place, k);
            for (const uint32_t pc : {0u, 4u, 0x44u, 0x100u, 0x24Cu}) {
                uint32_t base = 1;
                const bool function = pc == 0 || pc == 0x44 || pc == 0x24C;
                const SPUImage* const found = at(*s, place + pc, &base);
                CHECK(found == (everywhere || function ? &k.image : nullptr));
                CHECK_EQ(base, found ? place : 0u);
            }
            CHECK(at(*s, place + 0x250) == nullptr);
            if (place) CHECK(at(*s, place - 4) == nullptr);
            s->ls[place + 0x24F] ^= 0x80;
            CHECK(at(*s, place) == nullptr);
        }
        auto s = std::make_unique<Store>();
        s->put(0x6000, k), s->put(0x7000, k);                           // twice in one local store
        uint32_t base = 0;
        CHECK(at(*s, 0x6044, &base) == &k.image && base == 0x6000);
        CHECK(at(*s, 0x7044, &base) == &k.image && base == 0x7000);
        s->put(0x8004, k);                                              // no quadword begins there
        CHECK(at(*s, 0x8004) == nullptr);
        std::memcpy(s->ls + kLocalStore - 0x240, k.bytes.data(), 0x240);                       // it does not go round the end
        std::memcpy(s->ls, k.bytes.data() + 0x240, 0x10);
        CHECK(at(*s, kLocalStore - 0x240) == nullptr);
    }
}

// Several relocatable images begin with the same instructions, as compilers write them.
TEST_CASE(the_same_beginning) {
    Kept &a = make(40, 0, 0x100, {.relocatable = true}), &b = make(41, 0, 0x180, {.relocatable = true});
    std::memcpy(b.bytes.data(), a.bytes.data(), 0x40);
    b.image.hash = code_hash(b.bytes);
    add_image(a.image), add_image(b.image);
    auto s = std::make_unique<Store>();
    s->put(0x3000, a), s->put(0x4000, b);
    CHECK(at(*s, 0x3000) == &a.image && at(*s, 0x4000) == &b.image && at(*s, 0x4100) == &b.image && at(*s, 0x3100) == nullptr);
}

// More than one image is there: a part of a program was recompiled by itself, or a program twice.
TEST_CASE(which_one_first) {
    Kept &whole = make(50, 0x3000, 0x800, {.functions = {0, 0x10}}), &part = make(51, 0x3100, 0x100, {.functions = {0, 0x20}}), &moves = make(52, 0, 0x40, {.relocatable = true});
    std::memcpy(part.bytes.data(), whole.bytes.data() + 0x100, 0x100), part.image.hash = code_hash(part.bytes);
    std::memcpy(moves.bytes.data(), whole.bytes.data() + 0x400, 0x40), moves.image.hash = code_hash(moves.bytes);
    add_image(part.image), add_image(whole.image), add_image(moves.image);
    auto s = std::make_unique<Store>();
    s->put(0x3000, whole);
    CHECK(at(*s, 0x3000) == &whole.image);
    CHECK(at(*s, 0x3100) == &part.image && at(*s, 0x3120) == &part.image);                     // it has a function there
    CHECK(at(*s, 0x3104) == &whole.image);                              // neither has one: the longer one
    CHECK(at(*s, 0x3400) == &whole.image);                              // a fixed address first
    s->ls[0x37FF] ^= 1;
    CHECK(at(*s, 0x3000) == nullptr && at(*s, 0x3104) == &part.image && at(*s, 0x3400) == &moves.image);
    add_image(part.image);                                              // once more: nothing changes
    CHECK(at(*s, 0x3100) == &part.image);
}

TEST_CASE(refused) {
    nue_log_sink_desc sink;
    NUE_STRUCT_INIT(&sink);
    sink.kind = NUE_LOG_SINK_CALLBACK;
    sink.callback = count_errors;
    nue_log_sink_id id = 0;
    CHECK_EQ(nue_log_add_sink(&sink, &id), NUE_OK);
    struct Row { const char* what; void (*spoil)(Kept&); };
    const Row rows[] = {
        {"version", [](Kept& k) { ++k.image.version; }},
        {"no size", [](Kept& k) { k.image.size = 0; }},
        {"too large", [](Kept& k) { k.image.size = kLocalStore + 16; }},
        {"beyond the end", [](Kept& k) { k.image.address = kLocalStore - 0xF0; }},
        {"address", [](Kept& k) { k.image.address += 2; }},
        {"function before", [](Kept& k) { k.functions[0].address = 0x2FFC; }},
        {"function behind", [](Kept& k) { k.functions[0].address = 0x3100; }},
        {"function between two words", [](Kept& k) { k.functions[0].address = 0x3002; }},
        {"no functions", [](Kept& k) { k.image.functions = nullptr; }},
        {"hash", [](Kept& k) { k.image.hash ^= 1; }},
        {"bytes", [](Kept& k) { k.bytes[0xFF] ^= 1; }},
    };
    uint32_t seed = 60;
    for (const Row& row : rows) {
        Kept& k = make(seed++, 0x3000, 0x100);
        auto s = std::make_unique<Store>();
        s->put(0x3000, k);
        row.spoil(k);
        errors = 0;
        add_image(k.image);
        if (errors != 1 || at(*s, 0x3000)) { std::printf("  FAIL %s: %d errors\n", row.what, errors); ++nue_test::failures(); }
    }
    errors = 0;
    Kept& nameless = make(seed, 0x3000, 0x100, {.functions = {}});      // no name and no function: it says what lies there, and all of it is interpreted
    nameless.image.name = nullptr, nameless.image.functions = nullptr;
    add_image(nameless.image);
    auto s = std::make_unique<Store>();
    s->put(0x3000, nameless);
    CHECK(errors == 0 && at(*s, 0x3000) == &nameless.image);
    CHECK_EQ(nue_log_remove_sink(id), NUE_OK);
}

// Many images, registered by some threads while others look: whoever finds something finds the right one.
TEST_CASE(threads) {
    constexpr uint32_t kEach = 200;
    std::vector<Kept*> all;
    for (uint32_t n = 0; n < 4 * kEach; ++n) all.push_back(&make(1000 + n, n % 2 ? 0 : 0x3000 + n % 8 * 0x20, 0x100 + n % 5 * 0x40, {.relocatable = n % 2 != 0}));
    std::atomic<bool> done{false};
    std::atomic<int> wrong{0};
    std::vector<std::thread> threads;
    for (uint32_t t = 0; t < 4; ++t) threads.emplace_back([&, t] { for (uint32_t n = 0; n < kEach; ++n) add_image(all[t * kEach + n]->image); });
    for (uint32_t t = 0; t < 2; ++t) {
        threads.emplace_back([&, t] {
            auto s = std::make_unique<Store>();
            for (uint32_t n = t; !done; n = (n + 7) % (4 * kEach)) {
                const Kept& k = *all[n];
                const uint32_t place = k.image.relocatable ? 0x9000 : k.image.address;
                s->put(place, k);
                uint32_t base = 0;
                const SPUImage* const found = at(*s, place, &base);
                if (found && (found != &k.image || base != (k.image.relocatable ? place : 0))) ++wrong;
            }
        });
    }
    for (uint32_t t = 0; t < 4; ++t) threads[t].join();
    done = true;
    threads[4].join(), threads[5].join();
    CHECK_EQ(wrong.load(), 0);
    auto s = std::make_unique<Store>();
    int found = 0;
    for (const Kept* k : all) {
        const uint32_t place = k->image.relocatable ? 0x20000 : k->image.address;
        s->put(place, *k);
        found += at(*s, place) == &k->image;
    }
    CHECK_EQ(found, int(all.size()));
}

TEST_MAIN_BEGIN
RUN(hash);
RUN(two_at_one_address);
RUN(relocatable);
RUN(the_same_beginning);
RUN(which_one_first);
RUN(refused);
RUN(threads);
TEST_MAIN_END
