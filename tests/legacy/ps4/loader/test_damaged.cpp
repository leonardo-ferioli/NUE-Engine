// Damaged executables: cut at every length, every byte changed, thousands of random changes. Each gets an answer: an error that says something, or a file that is whole enough to be
// placed and relocated. The file ends where the readable memory ends, and so does the image, so a byte read or written behind either stops the test.
#include "nue_test.h"
#include "room.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/loader/linker.hpp"

#include <iterator>

using namespace nue::ps4test;
using namespace nue::legacy::ps4::loader;

constexpr uint64_t kLargestPlaced = 0x40000;             // images that a change makes larger than this are read and not placed

struct Random {                                           // xorshift: the same changes on every machine
    uint64_t state;
    uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state; }
    uint64_t below(uint64_t n) { return (next() >> 16) % n; }
};

// Of a few KB, with every table and every kind of relocation in it.
static WrittenImage victim(ImageKind kind, uint64_t link_base) {
    ImageWriter w(kind, "guest", {.link_base = link_base, .file_alignment = 16});
    const uint64_t personality = w.import("libc", "libc", "__gxx_personality_v0");
    const uint64_t start = w.function("start", Bytes(40, 0x90), {.personality = personality, .call_sites = {{0, 8, 32, 1}}, .actions = {1, 0}, .types = {0}});
    const uint64_t other = w.function("other", {0xC3}), table = w.data(uint64_t(0));
    w.pointer(table, other);
    w.import("libkernel", "libkernel", "sceKernelUsleep");
    w.import("libkernel", "libkernel", "__stack_chk_guard", SymbolKind::Data);
    w.import("libSceFoo", "libSceFoo", "maybe", SymbolKind::Function, Binding::Weak);
    w.relocation(Rel::Address64, w.data(uint64_t(0)), w.export_symbol("table", table, SymbolKind::Data, 8), 4);
    w.relocation(Rel::Pc32, w.data(uint64_t(0)), w.export_symbol("other", other), -4);
    w.thread_storage({1, 2, 3, 4}, 0x20, 16);
    const uint32_t variable = w.export_symbol("variable", 8, SymbolKind::Thread, 4);
    w.thread_index(8);
    w.import_thread_index("libc", "libc", "errno_of_thread");
    w.relocation(Rel::ThreadOffset64, w.data(uint64_t(0)), variable);
    w.relocation(Rel::ThreadOffset32, w.data(uint64_t(0)), variable);
    w.relocation(Rel::TlsOffset32, w.data(uint64_t(0)), variable);
    w.init(other);
    w.fini(other);
    w.init_array({other});
    w.fini_array({other});
    w.zeros(0x100);
    if (kind != ImageKind::SharedObject) w.process_parameters({.process_name = "guest", .main_thread_priority = 700, .flexible_memory = 1 << 20});
    w.entry(start);
    return w.finish();
}

struct Bench {
    Room file{0x10000}, image{kLargestPlaced + 0x10000};
    int refused = 0, read = 0, placed = 0, relocated = 0;

    void one(const Bytes& bytes, size_t length) {
        const std::span<const uint8_t> damaged = file.last(bytes.data(), length);
        ModuleFile m;
        std::string error;
        if (!parse_module(damaged, "eboot.bin", m, error)) {
            ++refused;
            if (error.find("eboot.bin") != 0 || error.size() < 20 || !m.segments.empty()) { std::printf("  \"%s\"\n", error.c_str()); CHECK(false); }
            return;
        }
        ++read;
        file_position(damaged, bytes.size() / 2);
        file_position(damaged, ~0ull);
        if (m.extent > kLargestPlaced) return;
        // what it says is in the image has to be there
        bool good = m.extent % 0x4000 == 0 && m.symbols.size() >= 1;
        const auto within = [&](uint64_t at, uint64_t count) { return !count || (at >= m.lowest && count <= m.extent && at - m.lowest <= m.extent - count); };
        for (const Segment& s : m.segments) good = good && (!s.loadable() || within(s.vaddr, s.memory_bytes));
        good = good && within(m.init_array, m.init_array_bytes) && within(m.fini_array, m.fini_array_bytes) && within(m.eh_frame_header, m.eh_frame_header_bytes) && within(m.tls, m.tls_file_bytes);
        good = good && (!m.program() || within(m.entry, 1)) && (!m.has_init || within(m.init, 1)) && m.tls_file_bytes <= m.tls_memory_bytes;
        for (const Relocation& r : m.relocations) good = good && r.symbol < m.symbols.size();
        CHECK(good);

        uint8_t* const at = image.end() - m.extent;       // its end is the end of the memory; before it is a mark
        std::memset(at - 0x40, 0xEE, 0x40);
        if (!copy_image(damaged, m, reinterpret_cast<uint64_t>(at))) { CHECK(false); return; }
        ++placed;
        const Resolver resolver{[](const Symbol& s) -> uint64_t { return s.binding == 2 ? 0 : 0x7F0012345000; }, [](const Symbol&, TlsPlace& out) { out = {2, 8, 0x100}; return true; }};
        if (relocate(m, {reinterpret_cast<uint64_t>(at), 1, 0x20}, resolver, error)) ++relocated;
        else if (error.find("eboot.bin: ") != 0) CHECK(false);
        bool untouched = true;
        for (int i = 1; i <= 0x40; ++i) untouched = untouched && at[-i] == 0xEE;
        CHECK(untouched);
    }
    void say(const char* what) const { std::printf("  %s: %d refused, %d read, %d placed, %d relocated\n", what, refused, read, placed, relocated); }
};

TEST_CASE(whole) {
    for (const ImageKind kind : {ImageKind::Program, ImageKind::SharedObject}) {
        const Bytes file = victim(kind, 0x40000).file;
        CHECK(file.size() < 0x4000);
        Bench b;
        b.one(file, file.size());
        b.one(self_of(file), self_of(file).size());
        CHECK_EQ(b.relocated, 2);
    }
}

TEST_CASE(cut_at_every_length) {
    const Bytes elf = victim(ImageKind::Program, 0).file, self = self_of(elf);
    for (const Bytes* file : {&elf, &self}) {
        Bench b;
        for (size_t length = 0; length < file->size(); ++length) b.one(*file, length);
        CHECK_EQ(b.refused, file->size());                // the last byte of both is one of the last relocation
        b.say(file == &elf ? "ELF" : "SELF");
    }
}

TEST_CASE(every_byte_changed) {
    const Bytes elf = victim(ImageKind::Program, 0).file, self = self_of(elf);
    for (const Bytes* file : {&elf, &self}) {
        Bench b;
        Bytes damaged = *file;
        for (size_t i = 0; i < damaged.size(); ++i) {
            const uint8_t was = damaged[i];
            for (const uint8_t now : {uint8_t(0), uint8_t(0xFF), uint8_t(0x7F), uint8_t(was ^ 1), uint8_t(was ^ 0x80), uint8_t(was + 8)}) {
                if (now == was) continue;
                damaged[i] = now;
                b.one(damaged, damaged.size());
            }
            damaged[i] = was;
        }
        b.say(file == &elf ? "ELF" : "SELF");
        CHECK(b.refused > 500 && b.relocated > 500);       // both ways of ending were tried
    }
}

TEST_CASE(random_changes) {
    Random random{0x9E3779B97F4A7C15};
    const Bytes files[] = {victim(ImageKind::Program, 0).file, victim(ImageKind::SharedObject, 0x7FFFFFFF0000).file, self_of(victim(ImageKind::Program, 0x400000).file)};
    for (const Bytes& file : files) {
        Bench b;
        Bytes damaged;
        for (int round = 0; round < 12000; ++round) {
            damaged = file;
            for (uint64_t n = 1 + random.below(3); n; --n) {
                switch (random.below(4)) {
                case 0: damaged[random.below(damaged.size())] = uint8_t(random.next()); break;
                case 1: {                                  // a number of 8 bytes that is likely to go wrong
                    const uint64_t edges[] = {0, 1, 7, 8, 0x18, 0x3FFF, 0x4000, file.size(), file.size() - 8, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 1ull << 32, 1ull << 63, ~0ull - 7, ~0ull};
                    put(damaged, random.below(damaged.size() / 8) * 8, edges[random.below(std::size(edges))]);
                    break;
                }
                case 2: {                                  // one of 4
                    const uint32_t edges[] = {0, 1, 0x7FFFFFFF, 0x80000000, ~0u, uint32_t(file.size()), 7, 0x61000010};
                    put(damaged, random.below(damaged.size() / 4) * 4, edges[random.below(std::size(edges))]);
                    break;
                }
                default: {                                 // a piece of the file in the place of another
                    const uint64_t bytes = 8 * (1 + random.below(7)), last = damaged.size() - bytes;
                    const uint64_t from = random.below(last / 8) * 8, to = random.below(last / 8) * 8;
                    std::memmove(damaged.data() + to, file.data() + from, static_cast<size_t>(bytes));
                }
                }
            }
            b.one(damaged, random.below(16) ? damaged.size() : random.below(damaged.size()));
        }
        b.say("random");
        CHECK(b.refused > 1000 && b.placed > 1000 && b.relocated > 100);
    }
}

TEST_MAIN_BEGIN
    RUN(whole);
    RUN(cut_at_every_length);
    RUN(every_byte_changed);
    RUN(random_changes);
TEST_MAIN_END
