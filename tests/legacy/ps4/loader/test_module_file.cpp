// Executables read and copied (module_file.hpp): files written by support/image_writer.hpp, which shares nothing with the reader, compared field by field, plain and inside a
// SELF; and one field at a time made wrong, with what the message has to say.
#include "nue_test.h"
#include "room.hpp"
#include "support/image_writer.hpp"

#include "nue_legacy/ps4/loader/module_file.hpp"

using namespace nue::ps4test;
using namespace nue::legacy::ps4::loader;

static std::string text_of(nue::legacy::ps4::Nid nid) { return nid.text; }

// A program with something of everything.
struct Made {
    WrittenImage image;
    uint64_t start, run, first, table, scratch, limit, usleep, guard;
    static constexpr uint64_t kZeros = 0x5000;
};
static Made program(WriterOptions options = {}) {
    Made m;
    ImageWriter w(ImageKind::Program, "eboot", options);
    m.start = w.function("start", {0x90, 0xC3});
    m.run = w.function("run", {0x31, 0xC0, 0xC3});
    m.first = w.function("first", {0xC3});
    m.limit = w.constant(100u);
    m.table = w.data(uint64_t(0x1122334455667788));
    m.scratch = w.zeros(Made::kZeros);
    w.pointer(m.table, m.run);
    m.usleep = w.import("libkernel", "libkernel", "sceKernelUsleep");
    w.import("libScePosix", "libkernel", "usleep");
    m.guard = w.import("libkernel", "libkernel", "__stack_chk_guard", SymbolKind::Data);
    w.import("libc", "libc", "printf");
    w.import("libSceFoo", "libSceFoo", "maybe", SymbolKind::Function, Binding::Weak);
    w.export_symbol("run", m.run, SymbolKind::Function, 3, "eboot_library");
    w.export_symbol("limit", m.limit, SymbolKind::Data, 4);
    w.plain_symbol("module_start", m.first);
    w.thread_storage({1, 2, 3, 4, 5}, 0x28, 16);
    w.export_symbol("counter", 8, SymbolKind::Thread, 4);
    w.init(m.first);
    w.fini(m.run);
    w.init_array({m.first, m.run});
    w.fini_array({m.run});
    w.preinit_array({m.start});
    w.process_parameters({.process_name = "guest", .main_thread_name = "main", .main_thread_priority = 700, .main_thread_stack = 0x100000, .flexible_memory = 64 << 20});
    w.need("libSceBar.prx");
    w.entry(m.run);
    m.image = w.finish();
    return m;
}

static void check_program(const ModuleFile& m, const Made& made) {
    const WrittenImage& i = made.image;
    const uint64_t base = i.link_base;
    CHECK_EQ(int(m.type), int(kTypeDynamicExec));
    CHECK(m.program() && !m.fixed());
    CHECK_EQ(m.entry, base + made.run);
    CHECK_EQ(m.lowest, base);
    CHECK_EQ(m.extent, i.extent);
    CHECK_EQ(m.extent, i.data.rva + 0x4000 + 0x8000);                      // 0x5000 of zeros need two pages
    CHECK_EQ(m.segments.size(), 8);
    CHECK_EQ(int(m.segments[0].type), int(kLoad));
    CHECK_EQ(m.segments[0].flags, kRead | kExecute);
    CHECK_EQ(int(m.segments[1].type), int(kRelro));
    CHECK_EQ(m.segments[2].flags, kRead | kWrite);
    CHECK_EQ(m.segments[2].vaddr, base + i.data.rva);
    CHECK_EQ(m.segments[2].file_offset, i.data.file);
    CHECK_EQ(m.segments[2].file_bytes, i.data.file_bytes);
    CHECK_EQ(m.segments[2].memory_bytes, 0x4000 + Made::kZeros);
    CHECK_EQ(m.segments[2].alignment, 0x4000);
    CHECK_EQ(int(m.segments[7].type), int(kDynlibData));
    CHECK_STR(m.name.c_str(), "eboot");
    CHECK_EQ(m.version, 0x101);
    CHECK_EQ(m.attributes, 2);
    CHECK_EQ(m.needed.size(), 4);
    if (m.needed.size() == 4) {
        CHECK_STR(m.needed[0].c_str(), "libkernel.prx");
        CHECK_STR(m.needed[1].c_str(), "libc.prx");
        CHECK_STR(m.needed[2].c_str(), "libSceFoo.prx");
        CHECK_STR(m.needed[3].c_str(), "libSceBar.prx");
    }
    CHECK_EQ(m.modules.size(), 3);
    if (m.modules.size() == 3) {
        CHECK_STR(m.modules[1].name.c_str(), "libc");
        CHECK_EQ(m.modules[1].id, 2);
        CHECK_EQ(m.modules[1].version, 0x101);
    }
    CHECK_EQ(m.libraries.size(), 4);
    if (m.libraries.size() == 4) {
        CHECK_STR(m.libraries[1].name.c_str(), "libScePosix");
        CHECK_EQ(m.libraries[1].id, 1);
        CHECK_EQ(m.libraries[1].version, 1);
        CHECK_EQ(m.libraries[1].attributes, 9);
    }
    CHECK_EQ(m.exported_libraries.size(), 2);
    if (m.exported_libraries.size() == 2) {
        CHECK_STR(m.exported_libraries[0].name.c_str(), "eboot_library");
        CHECK_EQ(m.exported_libraries[0].attributes, 1);
        CHECK_STR(m.exported_libraries[1].name.c_str(), "eboot");
    }

    CHECK_EQ(m.symbols.size(), 10);
    if (m.symbols.size() == 10) {
        CHECK(!m.symbols[0].defined && m.symbols[0].nid.empty() && m.symbols[0].binding == 0);
        const Symbol& usleep = m.symbols[1];
        CHECK_STR(usleep.nid.c_str(), "1jfXLRVzisc");                      // published
        CHECK(usleep.library == "libkernel" && usleep.module == "libkernel" && !usleep.defined && usleep.type == 2 && usleep.binding == 1);
        CHECK(m.symbols[2].library == "libScePosix" && m.symbols[2].module == "libkernel" && m.symbols[2].nid == text_of(nue::legacy::ps4::nid_of("usleep")));
        CHECK(m.symbols[3].type == 1 && !m.symbols[3].defined);
        CHECK_STR(m.symbols[4].nid.c_str(), "hcuQgD53UxM");
        CHECK(m.symbols[4].library == "libc" && m.symbols[4].module == "libc");
        CHECK(m.symbols[5].binding == 2 && m.symbols[5].library == "libSceFoo");
        const Symbol& run = m.symbols[6];
        CHECK(run.defined && run.library == "eboot_library" && run.module == "eboot" && run.nid == text_of(nue::legacy::ps4::nid_of("run")));
        CHECK_EQ(run.value, base + made.run);
        CHECK_EQ(run.size, 3);
        CHECK(m.symbols[7].library == "eboot" && m.symbols[7].type == 1);
        CHECK(m.symbols[8].nid == "module_start" && m.symbols[8].library.empty() && m.symbols[8].module.empty() && m.symbols[8].defined);
        CHECK(m.symbols[9].type == 6 && m.symbols[9].value == 8);
    }

    // general ones in their order, then the jump slots: 1 pointer, 1 data import, 4 of the arrays, 6 of the parameters, 4 functions
    CHECK_EQ(m.relocations.size(), 16);
    if (m.relocations.size() == 16) {
        CHECK(m.relocations[0].offset == base + made.table && m.relocations[0].type == kRelocationRelative && m.relocations[0].symbol == 0);
        CHECK_EQ(m.relocations[0].addend, int64_t(base + made.run));
        CHECK(m.relocations[1].type == kRelocationGlobalData && m.relocations[1].symbol == 3 && m.relocations[1].offset == base + made.guard);
        CHECK(m.relocations[12].type == kRelocationJumpSlot && m.relocations[12].symbol == 1 && m.relocations[12].offset == base + made.usleep);
        CHECK(m.relocations[15].type == kRelocationJumpSlot && m.relocations[15].symbol == 5);
    }
    CHECK(m.has_init && m.has_fini);
    CHECK_EQ(m.init, base + made.first);
    CHECK_EQ(m.fini, base + made.run);
    CHECK_EQ(m.init_array_bytes, 16);
    CHECK_EQ(m.fini_array_bytes, 8);
    CHECK_EQ(m.preinit_array_bytes, 8);
    CHECK(m.segment_at(m.init_array, 16) == &m.segments[1] && m.fini_array == m.init_array + 16 && m.preinit_array == m.fini_array + 8);
    CHECK_EQ(m.tls, base + i.thread_template.rva);
    CHECK_EQ(m.tls_file_bytes, 5);
    CHECK_EQ(m.tls_memory_bytes, 0x28);
    CHECK_EQ(m.tls_alignment, 16);
    CHECK_EQ(m.process_param, base + i.parameters.rva);
    CHECK_EQ(m.module_param, 0);
    CHECK_EQ(m.sdk_version, 0x05508001);
    CHECK_EQ(m.eh_frame_header, base + i.eh_frame_header.rva);
    CHECK_EQ(m.eh_frame_header_bytes, 12 + 3 * 8);
    for (int k = 0; k < 20; ++k) CHECK_EQ(m.fingerprint[k], 0xA0 + k);
}

TEST_CASE(program_fields) {
    for (const uint64_t base : {0ull, 0x400000ull}) for (const uint64_t alignment : {0x4000ull, 16ull}) {
        const Made made = program({.link_base = base, .file_alignment = alignment});
        ModuleFile m;
        std::string error;
        CHECK(parse_module(made.image.file, "/app0/eboot.bin", m, error));
        CHECK_STR(error.c_str(), "");
        CHECK_STR(m.path.c_str(), "/app0/eboot.bin");
        check_program(m, made);
        const Bytes self = self_of(made.image.file);
        ModuleFile inside;
        CHECK(self != made.image.file && parse_module(self, "eboot.bin", inside, error));
        CHECK_STR(error.c_str(), "");
        check_program(inside, made);
    }
}

TEST_CASE(shared_object) {
    ImageWriter w(ImageKind::SharedObject, "libhelper", {.sdk_version = 0x02000001});
    const uint64_t first = w.function("first", {0xC3});                    // at 0: a start that is not "none"
    w.init(first);
    w.export_symbol("helper", first);
    // more libraries than one digit can number
    for (int i = 0; i < 70; ++i) w.import("libNumber" + std::to_string(i), "libNumber" + std::to_string(i), "f");
    const WrittenImage image = w.finish();
    ModuleFile m;
    std::string error;
    CHECK(parse_module(image.file, "libhelper.prx", m, error));
    CHECK_STR(error.c_str(), "");
    CHECK(m.type == kTypeDynamic && !m.program() && !m.fixed());
    CHECK(m.has_init && m.init == 0 && !m.has_fini);
    CHECK_EQ(m.tls_memory_bytes, 0);
    CHECK_EQ(m.process_param, 0);
    CHECK_EQ(m.module_param, image.parameters.rva);
    CHECK_EQ(m.sdk_version, 0x02000001);
    CHECK_EQ(m.libraries.size(), 70);
    CHECK_EQ(m.symbols.size(), 72);
    for (size_t i = 2; i < m.symbols.size(); ++i) CHECK(m.symbols[i].library == "libNumber" + std::to_string(i - 2) && m.symbols[i].module == m.symbols[i].library);
}

TEST_CASE(fixed_program) {
    ImageWriter w(ImageKind::Fixed, "old", {.link_base = 0x400000});
    const uint64_t start = w.function("start", {0xC3}), at = w.data(uint64_t(0));
    w.pointer(at, start);
    WrittenImage image = w.finish();
    CHECK_EQ(get<uint64_t>(image.file, image.file_offset(at)), 0x400000 + start);          // the linker knew it: no relocation
    ModuleFile m;
    std::string error;
    CHECK(parse_module(image.file, "old.bin", m, error));
    CHECK(m.type == kTypeExec && m.fixed() && m.program() && m.lowest == 0x400000 && m.relocations.empty());
    CHECK_EQ(m.entry, 0x400000 + start);
    // and one that has no dynamic table at all
    put<uint32_t>(image.file, image.program_header(kDynamic), kNote);
    CHECK(parse_module(image.file, "old.bin", m, error));
    CHECK(m.symbols.size() == 1 && m.needed.empty() && m.name.empty());
}

TEST_CASE(symbols_counted_by_the_hash_table) {
    Made made = program();
    put<int64_t>(made.image.file, made.image.dynamic_value(kTagSymbolBytes) - 8, 0x6000FFFF);        // a tag nobody knows
    ModuleFile m;
    std::string error;
    CHECK(parse_module(made.image.file, "eboot.bin", m, error));
    CHECK_EQ(m.symbols.size(), 10);
}

TEST_CASE(copied) {
    const Made made = program({.link_base = 0x400000});
    const WrittenImage& i = made.image;
    ModuleFile m;
    std::string error;
    Bytes expected(i.extent);
    for (const auto& p : {i.code, i.relro, i.data}) std::memcpy(expected.data() + p.rva, i.file.data() + p.file, p.file_bytes);
    CHECK_EQ(get<uint64_t>(expected, made.table), 0x1122334455667788);
    for (const Bytes& file : {i.file, self_of(i.file)}) {
        CHECK(parse_module(file, "eboot.bin", m, error));
        Room room(m.extent);
        std::memset(room.begin(), 0xEE, room.bytes());
        CHECK(copy_image(file, m, room.base()));
        CHECK(std::memcmp(room.begin(), expected.data(), expected.size()) == 0);
        CHECK(room.bytes() == m.extent || room.begin()[m.extent] == 0xEE);
        // a file that is not the one: shorter than `m` says. Nothing is written
        std::memset(room.begin(), 0xEE, room.bytes());
        CHECK(!copy_image(std::span(file).first(file.size() / 2), m, room.base()));
        CHECK(room.begin()[0] == 0xEE && room.begin()[m.extent - 1] == 0xEE);
        ModuleFile other = m;
        other.extent -= 0x4000;
        CHECK(!copy_image(file, other, room.base()));
        CHECK(!copy_image(file, m, 0));
    }
}

TEST_CASE(positions) {
    const Made made = program();
    const WrittenImage& i = made.image;
    const Bytes self = self_of(i.file);
    const uint64_t last = i.data.file + i.data.file_bytes - 1;
    CHECK_EQ(file_position(i.file, last), last);
    CHECK_EQ(file_position(i.file, i.file.size()), ~0ull);
    for (const uint64_t at : {uint64_t(0), uint64_t(0x40), i.code.file, i.relro.file + 5, i.data.file, last, i.tables.file, i.dynamic.file}) {
        const uint64_t there = file_position(self, at);
        CHECK(there != ~0ull && there != at && self[there] == i.file[at]);
    }
    CHECK_EQ(file_position(self, last), file_position(self, i.data.file) + i.data.file_bytes - 1);
    CHECK_EQ(file_position(i.file, i.code.file - 1), i.code.file - 1);
    CHECK_EQ(file_position(self, i.code.file - 1), ~0ull);                 // between the headers and the first segment: in no piece
    CHECK_EQ(file_position(self_of(i.file, {.encrypted = 0}), last), ~0ull);
    CHECK_EQ(file_position({}, 0), ~0ull);
}

// The writer's own part in the code: the distances from an instruction's end to what it speaks of.
TEST_CASE(code_that_reaches) {
    ImageWriter w(ImageKind::Program, "eboot");
    const uint64_t usleep = w.import("libkernel", "libkernel", "sceKernelUsleep"), limit = w.constant(100u), flag = w.data(uint8_t(1));
    CHECK_EQ(w.next_function(), 16);
    // mov edi, [limit]; call [usleep]; mov byte [flag], 7; jmp <a function that comes later>
    const uint64_t start = w.function("start", {0x8B, 0x3D, 0, 0, 0, 0, 0xFF, 0x15, 0, 0, 0, 0, 0xC6, 0x05, 0, 0, 0, 0, 7, 0xE9, 0, 0, 0, 0}, {.reaches = {{2, limit}, {8, usleep}, {14, flag, 1}}});
    CHECK_EQ(start, 16);
    const uint64_t later = w.next_function();
    w.reach(start + 20, later);
    CHECK_EQ(w.function("later", {0xC3}), later);
    const WrittenImage image = w.finish();
    CHECK(image.functions.at("start") == start && image.functions.at("later") == later && image.entry == start);
    const auto distance = [&](uint64_t field) { return uint64_t(int64_t(get<int32_t>(image.file, image.file_offset(start + field)))); };
    CHECK_EQ(start + 6 + distance(2), limit);
    CHECK_EQ(start + 12 + distance(8), usleep);
    CHECK_EQ(start + 19 + distance(14), flag);
    CHECK_EQ(start + 24 + distance(20), later);
    CHECK_EQ(image.file[image.file_offset(start + 24)], 0xCC);             // between functions: a breakpoint
    CHECK(ImageWriter::thread_distance(0x28, 16) == 0x30 && ImageWriter::thread_distance(0x30, 16) == 0x30 && ImageWriter::thread_distance(1, 1) == 1);
}

// What the writer makes for exceptions, read back from the image: other packages build on it.
TEST_CASE(unwind_data) {
    for (const UnwindHeader form : {UnwindHeader::Whole, UnwindHeader::Early, UnwindHeader::TableOnly}) {
        ImageWriter w(ImageKind::Program, "eboot", {.unwind = form});
        const uint64_t personality = w.import("libc", "libc", "__gxx_personality_v0"), type = w.data(uint64_t(0));
        const uint64_t plain = w.function("plain", Bytes(5, 0x90));
        const uint64_t catches = w.function("catches", Bytes(300, 0x90), {.cfi = {0x41, 0x0E, 16}, .personality = personality,
            .call_sites = {{0, 5, 0, 0}, {5, 200, 0x100, 1}}, .actions = {2, 0, 1, 0x7D}, .types = {0, type}});
        w.function("bare", {0xC3}, {.unwind = false});
        const WrittenImage image = w.finish();
        ModuleFile m;
        std::string error;
        CHECK(parse_module(image.file, "eboot.bin", m, error));
        Room room(m.extent);
        CHECK(copy_image(image.file, m, room.base()));
        CHECK_EQ(m.eh_frame_header, image.eh_frame_header.rva);
        const auto at32 = [&](uint64_t rva) { return room.read<int32_t>(rva); };
        const auto reached = [&](uint64_t rva) { return rva + uint64_t(int64_t(at32(rva))); };
        const uint64_t header = m.eh_frame_header;
        uint64_t table = header;
        if (form != UnwindHeader::TableOnly) {
            const uint64_t version = form == UnwindHeader::Early ? header + 8 : header;
            CHECK_EQ(uint32_t(at32(version)), 0x3B031B01);
            CHECK_EQ(header + 4 + uint64_t(int64_t(at32(version + 4))), image.eh_frame.rva);
            CHECK_EQ(at32(version + 8), 2);
            table = version + 12;
        }
        CHECK_EQ(m.eh_frame_header_bytes, table + 16 - header);
        CHECK_EQ(at32(header - 4), 0);                                     // .eh_frame ends right before it
        const uint64_t functions[] = {plain, catches}, sizes[] = {5, 300};
        for (int k = 0; k < 2; ++k) {
            CHECK_EQ(header + uint64_t(int64_t(at32(table + 8 * k))), functions[k]);
            const uint64_t entry = header + uint64_t(int64_t(at32(table + 8 * k + 4))), common = entry + 4 - uint64_t(at32(entry + 4));
            CHECK_EQ(reached(entry + 8), functions[k]);
            CHECK_EQ(at32(entry + 12), int32_t(sizes[k]));
            CHECK((uint32_t(at32(entry)) + 4) % 8 == 0 && at32(common + 4) == 0 && room.begin()[common + 8] == 1);
            CHECK_STR(reinterpret_cast<const char*>(room.begin() + common + 9), k ? "zPLR" : "zR");
            CHECK_EQ(room.begin()[entry + 16], k ? 4 : 0);
            if (!k) continue;
            CHECK_EQ(reached(common + 9 + 5 + 3 + 1 + 1), personality);    // after the text, three numbers, the length and the encoding
            const uint64_t area = reached(entry + 17);
            const uint8_t* b = room.begin() + area;
            CHECK(area % 4 == 0 && b[0] == 0xFF && b[1] == 0x9B && b[3] == 0x01);
            const uint64_t types = area + 3 + b[2];                        // their end: the distance has one byte here
            CHECK_EQ(b[4], 10);                                            // the call sites: 0 5 0 0, 5 200(2 bytes) 0x100(2 bytes) 1
            CHECK(b[5] == 0 && b[6] == 5 && b[9] == 5 && b[10] == 0xC8 && b[11] == 0x01 && b[12] == 0x80 && b[13] == 0x02 && b[14] == 1);
            CHECK(b[15] == 2 && b[18] == 0x7D && types % 4 == 0);
            CHECK_EQ(at32(types - 4), 0);                                  // type 1: catch (...)
            CHECK_EQ(reached(types - 8), type);
        }
    }
}

// ---- one thing wrong at a time
static void refused(const Bytes& file, const char* word) {
    ModuleFile m;
    m.name = "before";
    std::string error;
    const bool read = parse_module(file, "eboot.bin", m, error);
    CHECK(!read && m.name.empty() && m.segments.empty());
    if (error.find("eboot.bin") != 0 || error.find(word) == std::string::npos) { std::printf("  \"%s\" does not say \"%s\"\n", error.c_str(), word); CHECK(false); }
}

TEST_CASE(containers_refused) {
    const Bytes good = program().image.file;
    const auto with = [&](uint64_t at, auto v) { Bytes b = good; put(b, at, v); return b; };
    refused({}, "too short");
    refused({'M', 'Z', 0}, "too short");
    refused(Bytes(4096, 0x5A), "neither an ELF nor a SELF");
    refused({0x7F, 'C', 'N', 'T', 0, 0, 0, 0}, "a package");
    refused({good.begin(), good.begin() + 0x3F}, "cut");
    refused(with(4, uint8_t(1)), "another machine");
    refused(with(5, uint8_t(2)), "another machine");
    refused(with(0x12, uint16_t(20)), "(number 20)");
    refused(with(7, uint8_t(0)), "another system");
    refused(with(0x10, uint16_t(3)), "type 0x3");
    refused(with(0x10, uint16_t(0xFE0C)), "stubs");
    refused(with(0x38, uint16_t(0)), "no program headers");
    refused(with(0x38, uint16_t(0xFFFF)), "outside the file");
    refused(with(0x36, uint16_t(32)), "32 bytes");
    refused(with(0x20, ~0ull - 8), "outside the file");

    refused(self_of(good, {.encrypted = 0}), "is encrypted: give the decrypted file");
    refused(self_of(good, {.encrypted = 2, .compressed = 2}), "is encrypted");
    refused(self_of(good, {.compressed = 7}), "is compressed");
    const Bytes self = self_of(good);
    const auto damaged = [&](uint64_t at, auto v) { Bytes b = self; put(b, at, v); return b; };
    refused({self.begin(), self.begin() + 0x10}, "cut");
    refused({self.begin(), self.begin() + 0x60}, "cut");
    refused(damaged(6, uint8_t(2)), "byte order");
    refused(damaged(0x20 + 8 * 0x20, 0), "without an ELF");
    refused(damaged(0x20 + 0x20 + 8, ~0ull), "does not have all of segment 0");             // where the piece of the code is
    refused(damaged(0x20 + 3 * 0x20 + 16, uint64_t(4)), "does not have all of segment 1");  // how long the piece of the second one is
}

TEST_CASE(segments_refused) {
    const Made made = program();
    const WrittenImage& i = made.image;
    const auto change = [&](uint64_t header, uint64_t field, auto v) { Bytes b = i.file; put(b, header + field, v); return b; };
    const uint64_t code = i.program_header(kLoad), relro = i.program_header(kRelro), data = i.program_header(kLoad, 1), thread = i.program_header(kTls);
    constexpr uint64_t kOffset = 8, kAddress = 16, kFileBytes = 32, kMemoryBytes = 40, kAlignment = 48;
    refused(change(code, kMemoryBytes, uint64_t(1)), "more bytes in the file");
    refused(change(data, kMemoryBytes, 1ull << 40), "no segment is that large");
    refused(change(data, kAddress, i.data.rva + 0x800), "inside a page");
    refused(change(data, kAddress, ~0ull << 14), "beyond the end");
    refused(change(relro, kAddress, uint64_t(0)), "overlap");
    refused(change(data, kAddress, i.relro.rva), "overlap");
    refused(change(data, kOffset, i.file.size() - 8), "does not have all of segment 2");
    refused(change(data, kOffset, ~0ull - 8), "does not have all of segment 2");
    refused(change(thread, kAlignment, uint64_t(3)), "aligned to 0x3");
    refused(change(thread, kAddress, i.extent + 0x4000), "outside its segments");
    refused(change(thread, kFileBytes, uint64_t(0x29)), "more bytes in the file");
    refused(change(i.program_header(kProcessParam), kAddress, i.extent - 8), "process parameters");
    refused(change(i.program_header(kEhFrameHeader), kAddress, ~0ull - 4), "unwind data");
    refused(change(0, 0x18, i.data.rva), "entry point");
    refused(change(0, 0x18, ~0ull), "entry point");
    Bytes b = i.file;
    for (const uint64_t header : {code, relro, data}) put(b, header, uint32_t(kNote));
    refused(b, "nothing in it is loaded");
}

TEST_CASE(tables_refused) {
    const Made made = program();
    const WrittenImage& i = made.image;
    const auto change = [&](uint64_t at, auto v) { Bytes b = i.file; put(b, at, v); return b; };
    const auto value = [&](int64_t tag, uint64_t v) { return change(i.dynamic_value(tag), v); };
    const auto renamed = [&](int64_t tag, int64_t other) { return change(i.dynamic_value(tag) - 8, other); };
    refused(change(i.program_header(kDynlibData), uint32_t(kNote)), "not the tables");
    refused(change(i.program_header(kDynlibData) + 8, uint64_t(i.file.size())), "strings, symbols and relocations");
    refused(change(i.program_header(kDynamic) + 8, uint64_t(i.file.size())), "dynamic table");
    refused(value(kTagStringBytes, i.tables.file_bytes), "strings");
    refused(value(kTagStrings, ~0ull), "strings");
    refused(value(kTagStringBytes, i.strings.file_bytes - 1), "the name of symbol 9");      // the last string has no end now
    refused(value(kTagStringBytes, 0), "a file it needs");
    refused(value(kTagSymbols, i.tables.file_bytes), "symbols");
    refused(value(kTagSymbolBytes, i.symbols.file_bytes - 1), "in the middle of one");
    refused(value(kTagSymbolEntry, 16), "symbols of 16 bytes");
    refused(value(kTagRelocationBytes, ~0ull / 0x18 * 0x18), "relocations");
    refused(value(kTagRelocationEntry, 16), "relocations of 16 bytes");
    refused(value(kTagPltRelocationType, 17), "without addends");
    refused(value(kTagJumpRelocations, i.tables.file_bytes - 8), "jump slots");
    refused(renamed(kTagJumpRelocations, 0x6000FFFF), "not their place");
    refused(renamed(kTagSymbols, 6), "ordinary ELF");
    refused(value(kTagNeeded, 0xFFFFFFF), "a file it needs");
    refused(value(kTagModuleInfo, 0xFFFFFFF), "this module");
    refused(value(kTagImportLibrary, 0xFFFFFFF), "a library it needs");
    refused(value(kTagImportLibraryAttributes, 200ull << 48), "library number 200");
    refused(value(kTagFingerprint, i.tables.file_bytes - 19), "fingerprint");
    refused(value(kTagInit, i.data.rva), "start function");
    refused(value(kTagInitArray, i.extent), "constructors");
    refused(value(kTagFiniArrayBytes, 7), "destructors");

    const auto name_of = [&](int number) { return i.strings.file + get<uint32_t>(i.file, i.symbols.file + number * 24); };
    refused(change(name_of(4) + 12, uint8_t('Z')), "does not name");                        // "NID#L#M": the library, then the module, then no second part
    refused(change(name_of(4) + 14, uint8_t('Z')), "does not name");
    refused(change(name_of(4) + 12, uint8_t('/')), "does not name");
    refused(change(name_of(4) + 13, uint8_t('A')), "does not name");
    refused(change(i.symbols.file + 24, 0x7FFFFFFFu), "the name of symbol 1");
    refused(change(i.relocations.file + 12, 10u), "relocation 0 names symbol 10 of 10");
    refused(change(i.jump_slots.file + 24 + 12, ~0u), "jump slot 1 names symbol");
}

TEST_MAIN_BEGIN
    RUN(program_fields);
    RUN(shared_object);
    RUN(fixed_program);
    RUN(symbols_counted_by_the_hash_table);
    RUN(copied);
    RUN(positions);
    RUN(code_that_reaches);
    RUN(unwind_data);
    RUN(containers_refused);
    RUN(segments_refused);
    RUN(tables_refused);
TEST_MAIN_END
