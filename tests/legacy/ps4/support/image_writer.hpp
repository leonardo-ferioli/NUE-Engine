// Executables of PlayStation 4 written in memory by a test: what the console's linker would make of a few functions and variables. Header only. It uses nothing of the loader or
// of the recompiler's readers: the numbers of the format are here once more, so that a mistake in theirs shows. The code is bytes, from any assembler or none.
//
//   using namespace nue::ps4test;
//   ImageWriter w(ImageKind::Program, "eboot");
//   const uint64_t usleep = w.import("libkernel", "libkernel", "sceKernelUsleep");        // the slot that will hold the function's address
//   const uint64_t limit = w.constant(100u), count = w.data(uint64_t(5)), table = w.data(uint64_t(0));
//   Assembler a;                                                                          // tests/legacy/x64/support/assembler.hpp
//   a.op(ZYDIS_MNEMONIC_MOV, {gpr(32, 7), mem(4, ZYDIS_REGISTER_RIP, 0x100)});
//   const size_t first = a.bytes.size() - 4;                                              // where that displacement is
//   a.op(ZYDIS_MNEMONIC_CALL, {mem(8, ZYDIS_REGISTER_RIP, 0x100)});
//   const size_t second = a.bytes.size() - 4;
//   a.ret();
//   const uint64_t start = w.function("start", a.finish(), {.reaches = {{first, limit}, {second, usleep}}});
//   w.pointer(table, start);                                                              // the loader writes the address of `start` there
//   w.entry(start);
//   const WrittenImage image = w.finish();                                                // image.file: the bytes of eboot.bin
//   const Bytes self = self_of(image.file);                                               // the same inside a SELF
//
// Every place is an RVA, a distance from the start of the image, and is final when it is given: address in memory = base + RVA, in the file = link_base + RVA. The image has
// three segments, each with a room of its own (WriterOptions): code with constants and unwind data; what is read-only once it is relocated, with the import slots, the template of
// the thread-local storage and the dynamic table; and data. A mistake of the test (no room, a place outside) ends the program with a line that says so.
#pragma once
#include "nue_legacy/ps4/bridge/nid.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace nue::ps4test {

using Bytes = std::vector<uint8_t>;
template <class T> T get(const Bytes& b, uint64_t at) { T v; std::memcpy(&v, b.data() + at, sizeof v); return v; }
template <class T> void put(Bytes& b, uint64_t at, T v) { std::memcpy(b.data() + at, &v, sizeof v); }
template <class T> void append(Bytes& b, T v) { b.resize(b.size() + sizeof v); put(b, b.size() - sizeof v, v); }
inline void append(Bytes& b, const Bytes& more) { b.insert(b.end(), more.begin(), more.end()); }
inline void uleb(Bytes& b, uint64_t v, size_t at_least = 1) {
    for (size_t n = 1;; ++n) {
        const uint8_t low = v & 0x7F;
        v >>= 7;
        const bool more = v || n < at_least;
        b.push_back(uint8_t(low | (more ? 0x80 : 0)));
        if (!more) return;
    }
}
[[noreturn]] inline void wrong_image(const std::string& what) { std::printf("image_writer: %s\n", what.c_str()); std::exit(3); }

enum class ImageKind : uint16_t { Fixed = 0xFE00, Program = 0xFE10, SharedObject = 0xFE18 };       // Fixed: works only at WriterOptions::link_base
enum class SymbolKind : uint8_t { None = 0, Data = 1, Function = 2, Thread = 6 };
enum class Binding : uint8_t { Local = 0, Global = 1, Weak = 2 };
enum class Rel : uint32_t { Address64 = 1, Pc32 = 2, Copy = 5, GlobalData = 6, JumpSlot = 7, Relative = 8, TlsModule64 = 16, TlsOffset64 = 17, ThreadOffset64 = 18, TlsOffset32 = 21, ThreadOffset32 = 23 };
// What PT_GNU_EH_FRAME covers. The console's files have all three: the whole header; one that starts some bytes before the header, whose relative fields then count from there;
// only the search table, with .eh_frame right before it.
enum class UnwindHeader : uint8_t { Whole, Early, TableOnly };

struct WriterOptions {
    uint64_t link_base = 0;                              // multiple of 0x4000
    uint64_t code_room = 0x8000, relro_room = 0x4000, data_room = 0x4000;
    uint64_t file_alignment = 0x4000;                    // of the segments in the file. The console wants 0x4000; 16 makes a file of a few KB for tests that try every byte of it
    uint32_t sdk_version = 0x05508001;
    bool parameters = true;                              // process or module parameters, if the test has not made them
    UnwindHeader unwind = UnwindHeader::Whole;
};
struct Reach { size_t field; uint64_t target; size_t after = 0; };       // the 4 bytes at `field` of the code are target - (end of the instruction); `after`: bytes of an immediate behind them
struct CallSite { uint32_t begin = 0, bytes = 0, landing_pad = 0, action = 0; };       // offsets in the function; landing_pad 0: none; action 0: clean up, else 1 + offset in `actions`
struct FunctionOptions {
    std::vector<Reach> reaches;
    bool unwind = true;                                  // a frame description entry
    Bytes cfi;                                           // its instructions; none: the function leaves the stack pointer alone
    uint64_t personality = 0;                            // the slot of an import: __gxx_personality_v0
    std::vector<CallSite> call_sites;                    // with these it has a language-specific data area
    Bytes actions;                                       // its action table as it is, and the types that the table numbers from 1: slots with the address of a type_info; 0: catch (...)
    std::vector<uint64_t> types;
};
struct ProcessParameters {                               // 0 and null: a null pointer
    const char *process_name = nullptr, *main_thread_name = nullptr;
    uint32_t main_thread_priority = 0, main_thread_stack = 0;
    uint64_t flexible_memory = 0, libc_parameters = 0;   // bytes; the RVA of the program's own structure
};

struct WrittenImage {
    struct Part { uint64_t rva = 0, file = 0, file_bytes = 0, memory_bytes = 0; };        // `file`: offset in `file` below, before self_of
    Bytes file;
    ImageKind kind = ImageKind::Program;
    uint64_t link_base = 0, extent = 0, entry = 0;       // extent: in whole pages
    std::map<std::string, uint64_t> functions;
    Part code, relro, data, dynamic, eh_frame, eh_frame_header, thread_template, parameters;
    Part tables, strings, symbols, hash, relocations, jump_slots;                         // not a part of the image: no RVA

    uint64_t file_offset(uint64_t rva) const {
        for (const Part& p : {code, relro, data}) if (rva >= p.rva && rva - p.rva < p.file_bytes) return p.file + (rva - p.rva);
        wrong_image("nothing of the file is at that RVA");
    }
    uint64_t dynamic_value(int64_t tag) const {          // where the value of the first entry with this tag is in the file
        for (uint64_t at = dynamic.file; at < dynamic.file + dynamic.file_bytes; at += 16) if (get<int64_t>(file, at) == tag) return at + 8;
        wrong_image("no such entry in the dynamic table");
    }
    uint64_t program_header(uint32_t type, int number = 0) const {                        // where it is in the file
        for (unsigned i = 0; i < get<uint16_t>(file, 0x38); ++i) if (get<uint32_t>(file, 0x40 + i * 0x38) == type && number-- == 0) return 0x40 + i * 0x38;
        wrong_image("no such program header");
    }
};

// The number of a library or module in a name: base 64, no leading zeros.
inline std::string id_digits(uint32_t v) {
    std::string s;
    do { s.insert(s.begin(), "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-"[v & 63]); v >>= 6; } while (v);
    return s;
}

class ImageWriter {
public:
    ImageWriter(ImageKind kind, std::string name, WriterOptions options = {}) : kind_(kind), name_(std::move(name)), o_(options) {
        if ((o_.link_base | o_.code_room | o_.relro_room | o_.data_room) % 0x4000 || !o_.code_room || !o_.relro_room || !o_.data_room) wrong_image("rooms and link_base are multiples of 0x4000");
        code_ = {0, o_.code_room, {}, "code"};
        relro_ = {o_.code_room, o_.relro_room, {}, "relro"};
        data_ = {o_.code_room + o_.relro_room, o_.data_room, {}, "data"};
        symbols_.push_back({});
    }

    // ---- code and data. Each answers where it went
    uint64_t next_function() const { return code_.rva + (code_.bytes.size() + 15) / 16 * 16; }           // until something else is added to the code
    uint64_t function(const std::string& name, const Bytes& code, FunctionOptions options = {}) {
        const uint64_t rva = add(code_, code.data(), code.size(), 16, 0xCC);
        for (const Reach& r : options.reaches) reach(rva + r.field, r.target, r.after);
        functions_.push_back({name, rva, code.size(), std::move(options), 0});
        return rva;
    }
    void reach(uint64_t field, uint64_t target, size_t after = 0) { poke(field, static_cast<int32_t>(target - (field + 4 + after))); }       // for a target that comes later
    uint64_t constant_bytes(const Bytes& b, size_t alignment = 1) { return add(code_, b.data(), b.size(), alignment); }       // read-only, in the segment of the code
    uint64_t relro_bytes(const Bytes& b, size_t alignment = 1) { return add(relro_, b.data(), b.size(), alignment); }         // read-only once relocated
    uint64_t data_bytes(const Bytes& b, size_t alignment = 1) { return add(data_, b.data(), b.size(), alignment); }
    template <class T> uint64_t constant(const T& v) { static_assert(std::is_trivially_copyable_v<T>); return add(code_, &v, sizeof v, alignof(T)); }
    template <class T> uint64_t relro(const T& v) { static_assert(std::is_trivially_copyable_v<T>); return add(relro_, &v, sizeof v, alignof(T)); }
    template <class T> uint64_t data(const T& v) { static_assert(std::is_trivially_copyable_v<T>); return add(data_, &v, sizeof v, alignof(T)); }
    uint64_t zeros(uint64_t bytes, uint64_t alignment = 16) {                            // behind the data, in memory only
        zeros_ = (zeros_ + alignment - 1) / alignment * alignment;
        const uint64_t rva = data_.rva + data_.room + zeros_;
        zeros_ += bytes;
        return rva;
    }
    template <class T> void poke(uint64_t rva, T v) {                                    // over something that is there already
        for (Region* r : {&code_, &relro_, &data_})
            if (rva >= r->rva && rva - r->rva + sizeof v <= r->bytes.size()) { put(r->bytes, rva - r->rva, v); return; }
        wrong_image("nothing was written at RVA " + std::to_string(rva) + " yet");
    }
    void pointer(uint64_t at, uint64_t target) {                                         // 8 bytes that hold an address of this image
        if (kind_ == ImageKind::Fixed) poke(at, o_.link_base + target);
        else relocation(Rel::Relative, at, 0, int64_t(o_.link_base + target));
    }

    // ---- symbols. The number of a symbol is its place in the table of the file
    uint32_t import_symbol(const std::string& library, const std::string& module, const std::string& name, SymbolKind kind = SymbolKind::Function, Binding binding = Binding::Global) {
        const std::string whole = encoded(name, library_id(imported_, library), module_id(module));
        for (uint32_t i = 1; i < symbols_.size(); ++i) if (symbols_[i].name == whole && !symbols_[i].defined) return i;
        symbols_.push_back({whole, kind, binding, false, 0, 0});
        return uint32_t(symbols_.size() - 1);
    }
    uint64_t import(const std::string& library, const std::string& module, const std::string& name, SymbolKind kind = SymbolKind::Function, Binding binding = Binding::Global) {
        const uint32_t symbol = import_symbol(library, module, name, kind, binding);
        const uint64_t slot = relro(uint64_t(0));
        relocation(kind == SymbolKind::Function ? Rel::JumpSlot : Rel::GlobalData, slot, symbol);
        return slot;
    }
    // `value`: an RVA, of a thread-local variable its offset in the block. Without `library`, one with the name of the module.
    uint32_t export_symbol(const std::string& name, uint64_t value, SymbolKind kind = SymbolKind::Function, uint64_t size = 0, const std::string& library = "") {
        symbols_.push_back({encoded(name, library_id(exported_, library.empty() ? name_ : library), 0), kind, Binding::Global, true, value, size});
        return uint32_t(symbols_.size() - 1);
    }
    uint32_t plain_symbol(const std::string& name, uint64_t value, Binding binding = Binding::Global) {   // defined, with its name as it is and no library
        symbols_.push_back({name, SymbolKind::Function, binding, true, value, 0});
        return uint32_t(symbols_.size() - 1);
    }
    // As it goes into the file. The addend of Rel::Relative is an address: link_base + RVA.
    void relocation(Rel type, uint64_t at, uint32_t symbol = 0, int64_t addend = 0) { (type == Rel::JumpSlot ? jump_slots_ : relocations_).push_back({at, type, symbol, addend}); }

    // ---- thread-local storage: a copy of `initial` and zeros up to `memory_bytes` for each thread
    uint64_t thread_storage(const Bytes& initial, uint64_t memory_bytes, uint64_t alignment) {
        thread_template_ = {add(relro_, initial.data(), initial.size(), size_t(alignment)), 0, initial.size(), memory_bytes};
        thread_alignment_ = alignment;
        return thread_template_.rva;
    }
    // How far below the thread pointer the block of a program is, whose storage always comes first: its variable at `offset` is at fs:[offset - distance].
    static uint64_t thread_distance(uint64_t memory_bytes, uint64_t alignment) { return (memory_bytes + alignment - 1) / alignment * alignment; }
    uint64_t thread_index(uint64_t offset) {                                             // {module, offset} for __tls_get_addr, of a variable of this image
        const uint64_t at = relro_bytes(Bytes(16), 16);
        relocation(Rel::TlsModule64, at);
        poke(at + 8, offset);
        return at;
    }
    uint64_t import_thread_index(const std::string& library, const std::string& module, const std::string& name) {      // of a variable of another image
        const uint32_t symbol = import_symbol(library, module, name, SymbolKind::Thread);
        const uint64_t at = relro_bytes(Bytes(16), 16);
        relocation(Rel::TlsModule64, at, symbol);
        relocation(Rel::TlsOffset64, at + 8, symbol);
        return at;
    }

    // ---- what the loader and the system look for
    void entry(uint64_t rva) { entry_ = rva; has_entry_ = true; }                         // without it: the first function of a program
    void init(uint64_t rva) { dynamic_.push_back({0x0C, o_.link_base + rva}); }           // DT_INIT, DT_FINI
    void fini(uint64_t rva) { dynamic_.push_back({0x0D, o_.link_base + rva}); }
    uint64_t init_array(const std::vector<uint64_t>& functions) { return array(functions, 0x19, 0x1B); }
    uint64_t fini_array(const std::vector<uint64_t>& functions) { return array(functions, 0x1A, 0x1C); }
    uint64_t preinit_array(const std::vector<uint64_t>& functions) { return array(functions, 0x20, 0x21); }
    void need(const std::string& file) { for (const std::string& n : needed_) if (n == file) return; needed_.push_back(file); }       // imports ask for "<module>.prx" by themselves
    uint64_t process_parameters(const ProcessParameters& p = {}) {
        const uint64_t at = data_bytes(Bytes(0x60), 8);
        poke<uint64_t>(at, 0x60);
        poke<uint32_t>(at + 8, 0x4942524F);                                              // "ORBI"
        poke<uint32_t>(at + 12, 8);
        poke<uint64_t>(at + 16, o_.sdk_version);
        const auto field = [&](int number, uint64_t target) { if (target) pointer(at + 0x18 + 8 * number, target); };
        const auto text = [&](const char* s) { return s ? data_bytes(Bytes(s, s + std::strlen(s) + 1)) : 0; };
        field(0, text(p.process_name));
        field(1, text(p.main_thread_name));
        field(2, p.main_thread_priority ? data(p.main_thread_priority) : 0);
        field(3, p.main_thread_stack ? data(p.main_thread_stack) : 0);
        field(4, p.libc_parameters);
        if (p.flexible_memory) {
            const uint64_t memory = data_bytes(Bytes(0x38), 8);
            poke<uint64_t>(memory, 0x38);
            pointer(memory + 0x10, data(p.flexible_memory));
            field(5, memory);
        }
        parameters_ = {at, 0, 0x60, 0x60};
        return at;
    }
    uint64_t module_parameters() {
        const uint64_t at = relro_bytes(Bytes(0x18), 8);
        poke<uint64_t>(at, 0x18);
        poke<uint32_t>(at + 8, 0x3C13F4BF);
        poke<uint32_t>(at + 12, 1);
        poke<uint32_t>(at + 16, o_.sdk_version);
        parameters_ = {at, 0, 0x18, 0x18};
        return at;
    }

    WrittenImage finish() {                                                               // once, the last thing
        if (o_.parameters && !parameters_.memory_bytes) { if (kind_ == ImageKind::SharedObject) module_parameters(); else process_parameters(); }
        if (code_.bytes.empty()) code_.bytes.push_back(0xC3);
        out_.kind = kind_;
        out_.link_base = o_.link_base;
        out_.entry = has_entry_ ? entry_ : functions_.empty() ? 0 : functions_.front().rva;
        for (const Function& f : functions_) out_.functions[f.name] = f.rva;
        unwind_tables();
        const Bytes tables = tables_behind();
        write_file(tables);
        return std::move(out_);
    }

private:
    struct Region { uint64_t rva = 0, room = 0; Bytes bytes; const char* name = ""; };
    struct Function { std::string name; uint64_t rva, bytes; FunctionOptions options; uint64_t handler_data; };
    struct Symbol { std::string name; SymbolKind kind = SymbolKind::None; Binding binding = Binding::Local; bool defined = false; uint64_t value = 0, size = 0; };
    struct Relocation { uint64_t at; Rel type; uint32_t symbol; int64_t addend; };
    struct Named { std::string name; uint16_t id; };
    struct Entry { int64_t tag; uint64_t value; };
    struct Header { uint32_t type, flags; WrittenImage::Part part; uint64_t alignment; bool mapped = true; };

    uint64_t add(Region& r, const void* p, size_t n, size_t alignment, uint8_t fill = 0) {
        while (r.bytes.size() % alignment) r.bytes.push_back(fill);
        const uint64_t at = r.rva + r.bytes.size();
        r.bytes.resize(r.bytes.size() + n);
        if (n) std::memcpy(r.bytes.data() + (at - r.rva), p, n);
        if (r.bytes.size() > r.room) wrong_image(std::string("no room for more ") + r.name + ": make its room in WriterOptions larger");
        return at;
    }
    uint64_t array(const std::vector<uint64_t>& functions, int64_t tag, int64_t bytes_tag) {
        const uint64_t at = relro_bytes(Bytes(functions.size() * 8), 8);
        for (size_t i = 0; i < functions.size(); ++i) pointer(at + i * 8, functions[i]);
        dynamic_.push_back({tag, o_.link_base + at});
        dynamic_.push_back({bytes_tag, functions.size() * 8});
        return at;
    }
    static std::string encoded(const std::string& name, uint32_t library, uint32_t module) {
        return std::string(std::string_view(legacy::ps4::nid_of(name))) + "#" + id_digits(library) + "#" + id_digits(module);
    }
    uint16_t library_id(std::vector<Named>& list, const std::string& name) {              // imported and exported ones share one row of numbers
        for (const Named& n : list) if (n.name == name) return n.id;
        list.push_back({name, uint16_t(imported_.size() + exported_.size())});
        return list.back().id;
    }
    uint16_t module_id(const std::string& name) {                                         // 0 is this one
        for (const Named& n : modules_) if (n.name == name) return n.id;
        modules_.push_back({name, uint16_t(modules_.size() + 1)});
        need(name + ".prx");
        return modules_.back().id;
    }

    // ---- .gcc_except_table, .eh_frame and its header
    static Bytes handler_data(const FunctionOptions& f, uint64_t rva) {                   // rva: multiple of 4
        Bytes sites, body = {0x01};                                                       // uleb128
        for (const CallSite& s : f.call_sites) for (const uint32_t v : {s.begin, s.bytes, s.landing_pad, s.action}) uleb(sites, v);
        uleb(body, sites.size());
        append(body, sites);
        append(body, f.actions);
        Bytes b = {0xFF, uint8_t(f.types.empty() ? 0xFF : 0x9B)};                         // landing pads relative to the function; types: indirect, relative to their place, 4 bytes
        if (f.types.empty()) { append(b, body); return b; }
        for (size_t n = 1;; ++n) {                                                        // the distance to the end of the types depends on how long its own number is
            const size_t padding = (4 - (b.size() + n + body.size()) % 4) % 4;
            Bytes distance;
            uleb(distance, body.size() + padding + f.types.size() * 4, n);
            if (distance.size() != n) continue;
            append(b, distance);
            append(b, body);
            b.resize(b.size() + padding);
            break;
        }
        for (size_t i = f.types.size(); i-- > 0;) append(b, f.types[i] ? static_cast<int32_t>(f.types[i] - (rva + b.size())) : 0);       // number 1 is the last
        return b;
    }
    void unwind_tables() {
        size_t described = 0;
        for (Function& f : functions_) {
            if (f.options.unwind) ++described;
            if (f.options.call_sites.empty()) continue;
            const uint64_t at = code_.rva + (code_.bytes.size() + 3) / 4 * 4;
            const Bytes b = handler_data(f.options, at);
            f.handler_data = add(code_, b.data(), b.size(), 4);
        }
        if (!described) return;
        const uint64_t at = code_.rva + (code_.bytes.size() + 7) / 8 * 8;
        Bytes f, table;
        std::map<std::pair<uint64_t, bool>, size_t> parents;                              // personality, data area -> the common entry
        std::vector<std::pair<uint64_t, uint64_t>> entries;
        const auto relative = [&](uint64_t target) { append(f, target ? static_cast<int32_t>(target - (at + f.size())) : 0); };
        const auto close = [&](size_t start) { while (f.size() % 8) f.push_back(0); put(f, start, uint32_t(f.size() - start - 4)); };
        for (const Function& fn : functions_) {
            if (!fn.options.unwind) continue;
            const uint64_t personality = fn.options.personality;
            const bool data_area = fn.handler_data != 0;
            const auto [parent, fresh] = parents.try_emplace({personality, data_area}, f.size());
            if (fresh) {
                const size_t start = f.size();
                append(f, uint64_t(0));                                                   // length; 0: a common entry
                f.push_back(1);
                f.push_back('z');
                if (personality) f.push_back('P');
                if (data_area) f.push_back('L');
                append(f, Bytes{'R', 0, 1, 0x78, 16, uint8_t((personality ? 5 : 0) + (data_area ? 1 : 0) + 1)});         // code in 1s, data in -8s, the return address is register 16
                if (personality) { f.push_back(0x9B); relative(personality); }
                if (data_area) f.push_back(0x1B);
                append(f, Bytes{0x1B, 0x0C, 7, 8, 0x90, 1});                              // the frame is at rsp + 8, the return address 8 below it
                close(start);
            }
            const size_t start = f.size();
            entries.push_back({fn.rva, at + start});
            append(f, uint32_t(0));
            append(f, uint32_t(f.size() - parent->second));
            relative(fn.rva);
            append(f, uint32_t(fn.bytes));
            f.push_back(data_area ? 4 : 0);
            if (data_area) relative(fn.handler_data);
            append(f, fn.options.cfi);
            close(start);
        }
        append(f, uint32_t(0));
        out_.eh_frame = {add(code_, f.data(), f.size(), 8), 0, f.size(), f.size()};
        const uint64_t header = at + f.size();
        if (o_.unwind == UnwindHeader::Early) append(table, uint64_t(0));
        if (o_.unwind != UnwindHeader::TableOnly) {
            append(table, Bytes{1, 0x1B, 0x03, 0x3B});
            append(table, static_cast<int32_t>(at - (header + 4)));
            append(table, uint32_t(entries.size()));
        }
        for (const auto& [function, entry] : entries) { append(table, static_cast<int32_t>(function - header)); append(table, static_cast<int32_t>(entry - header)); }
        out_.eh_frame_header = {add(code_, table.data(), table.size(), 4), 0, table.size(), table.size()};
    }

    // ---- strings, symbols, hash table, relocations; and the dynamic table that says where they are
    Bytes tables_behind() {
        Bytes strings(1);
        std::map<std::string, uint32_t> known;
        const auto text = [&](const std::string& s) {
            if (s.empty()) return uint32_t(0);
            const auto [i, fresh] = known.try_emplace(s, uint32_t(strings.size()));
            if (fresh) strings.insert(strings.end(), s.c_str(), s.c_str() + s.size() + 1);
            return i->second;
        };
        const auto packed = [&](const std::string& name, uint16_t version, uint16_t id) { return uint64_t(text(name)) | uint64_t(version) << 32 | uint64_t(id) << 48; };
        std::vector<Entry> d;
        for (const std::string& n : needed_) d.push_back({1, text(n)});
        d.insert(d.end(), dynamic_.begin(), dynamic_.end());
        d.push_back({0x61000009, text(name_ + ".elf")});
        d.push_back({0x6100000D, packed(name_, 0x101, 0)});
        d.push_back({0x61000011, 0x0002});                                                // attributes of the module 0
        for (const Named& m : modules_) d.push_back({0x6100000F, packed(m.name, 0x101, m.id)});
        for (const Named& l : exported_) { d.push_back({0x61000013, packed(l.name, 1, l.id)}); d.push_back({0x61000017, uint64_t(l.id) << 48 | 1}); }
        for (const Named& l : imported_) { d.push_back({0x61000015, packed(l.name, 1, l.id)}); d.push_back({0x61000019, uint64_t(l.id) << 48 | 9}); }

        Bytes symbols, hash, relocations, jump_slots;
        const uint32_t buckets = uint32_t(symbols_.size() / 4 + 1);
        std::vector<uint32_t> first(buckets), next(symbols_.size());
        for (uint32_t i = 0; i < symbols_.size(); ++i) {
            const Symbol& s = symbols_[i];
            append(symbols, text(s.name));
            symbols.push_back(uint8_t(unsigned(s.binding) << 4 | unsigned(s.kind)));
            symbols.push_back(0);
            append(symbols, uint16_t(s.defined ? 1 : 0));
            append(symbols, uint64_t(s.defined && s.kind != SymbolKind::Thread ? o_.link_base + s.value : s.value));
            append(symbols, s.size);
            if (!i) continue;
            uint32_t h = 0;
            for (const char c : s.name) { h = (h << 4) + uint8_t(c); const uint32_t top = h & 0xF0000000; h = (h ^ top >> 24) & ~top; }
            next[i] = first[h % buckets];
            first[h % buckets] = i;
        }
        append(hash, buckets);
        append(hash, uint32_t(symbols_.size()));
        for (const auto* list : {&first, &next}) for (const uint32_t v : *list) append(hash, v);
        const auto write = [&](Bytes& b, const std::vector<Relocation>& list) {
            for (const Relocation& r : list) { append(b, o_.link_base + r.at); append(b, uint32_t(r.type)); append(b, r.symbol); append(b, r.addend); }
        };
        write(relocations, relocations_);
        write(jump_slots, jump_slots_);

        Bytes t;
        for (uint8_t i = 0; i < 24; ++i) t.push_back(uint8_t(i < 20 ? 0xA0 + i : 0));      // the fingerprint
        const auto place = [&](WrittenImage::Part& part, const Bytes& b) { while (t.size() % 8) t.push_back(0); part.file = t.size(); part.file_bytes = b.size(); append(t, b); };
        place(out_.strings, strings);
        place(out_.symbols, symbols);
        place(out_.hash, hash);
        place(out_.relocations, relocations);
        place(out_.jump_slots, jump_slots);
        const uint64_t values[][2] = {
            {0x61000007, 0}, {0x61000025, out_.hash.file}, {0x6100003D, hash.size()}, {0x61000027, o_.link_base + relro_.rva}, {0x61000029, out_.jump_slots.file},
            {0x6100002D, jump_slots.size()}, {0x6100002B, 7}, {0x6100002F, out_.relocations.file}, {0x61000031, relocations.size()}, {0x61000033, 0x18},
            {0x61000035, out_.strings.file}, {0x61000037, strings.size()}, {0x61000039, out_.symbols.file}, {0x6100003F, symbols.size()}, {0x6100003B, 0x18},
            {0x60000005, 8}, {0x1E, 0}, {0x15, 0}, {0, 0}};
        for (const auto& v : values) d.push_back({int64_t(v[0]), v[1]});
        Bytes table;
        for (const Entry& e : d) { append(table, e.tag); append(table, e.value); }
        out_.dynamic = {add(relro_, table.data(), table.size(), 16), 0, table.size(), table.size()};
        return t;
    }

    void write_file(const Bytes& tables) {
        std::vector<Header> headers;
        out_.code = {code_.rva, 0, code_.bytes.size(), code_.room};
        out_.relro = {relro_.rva, 0, relro_.bytes.size(), relro_.room};
        out_.data = {data_.rva, 0, data_.bytes.size(), data_.room + zeros_};
        out_.extent = data_.rva + (data_.room + zeros_ + 0x3FFF) / 0x4000 * 0x4000;
        out_.thread_template = thread_template_;
        out_.parameters = parameters_;
        const size_t count = 5 + (parameters_.memory_bytes != 0) + (thread_template_.memory_bytes != 0) + (out_.eh_frame_header.memory_bytes != 0);
        Bytes& f = out_.file;
        f.assign(0x40 + count * 0x38, 0);
        const auto place = [&](WrittenImage::Part& p, const Bytes& b, uint64_t alignment) { f.resize((f.size() + alignment - 1) / alignment * alignment); p.file = f.size(); append(f, b); };
        place(out_.code, code_.bytes, o_.file_alignment);
        place(out_.relro, relro_.bytes, o_.file_alignment);
        place(out_.data, data_.bytes, o_.file_alignment);
        place(out_.tables, tables, 16);
        out_.tables.file_bytes = tables.size();
        for (WrittenImage::Part* p : {&out_.strings, &out_.symbols, &out_.hash, &out_.relocations, &out_.jump_slots}) p->file += out_.tables.file;
        for (WrittenImage::Part* p : {&out_.dynamic, &out_.thread_template, &out_.parameters, &out_.eh_frame, &out_.eh_frame_header}) if (p->file_bytes) p->file = out_.file_offset(p->rva);

        headers.push_back({1, 5, out_.code, 0x4000});
        headers.push_back({0x61000010, 4, out_.relro, 0x4000});
        headers.push_back({1, 6, out_.data, 0x4000});
        if (parameters_.memory_bytes) headers.push_back({kind_ == ImageKind::SharedObject ? 0x61000002u : 0x61000001u, 4, out_.parameters, 8});
        headers.push_back({2, 6, out_.dynamic, 8});
        if (thread_template_.memory_bytes) headers.push_back({7, 4, out_.thread_template, thread_alignment_});
        if (out_.eh_frame_header.memory_bytes) headers.push_back({0x6474E550, 4, out_.eh_frame_header, 4});
        headers.push_back({0x61000000, 4, out_.tables, 16, false});
        if (headers.size() != count) wrong_image("the program headers were not counted right");

        const uint8_t ident[16] = {0x7F, 'E', 'L', 'F', 2, 1, 1, 9};                      // 64 bits, little-endian, FreeBSD
        std::memcpy(f.data(), ident, sizeof ident);
        put(f, 0x10, uint16_t(kind_));
        put(f, 0x12, uint16_t(62));                                                       // x86-64
        put(f, 0x14, uint32_t(1));
        put(f, 0x18, kind_ == ImageKind::SharedObject ? uint64_t(0) : o_.link_base + out_.entry);
        put(f, 0x20, uint64_t(0x40));
        put(f, 0x34, uint16_t(0x40));
        put(f, 0x36, uint16_t(0x38));
        put(f, 0x38, uint16_t(count));
        for (size_t i = 0; i < count; ++i) {
            const Header& h = headers[i];
            const uint64_t at = 0x40 + i * 0x38, address = h.mapped ? o_.link_base + h.part.rva : 0;
            put(f, at, h.type);
            put(f, at + 4, h.flags);
            const uint64_t rest[6] = {h.part.file, address, address, h.part.file_bytes, h.part.memory_bytes, h.alignment};
            std::memcpy(f.data() + at + 8, rest, sizeof rest);
        }
    }

    ImageKind kind_;
    std::string name_;
    WriterOptions o_;
    Region code_, relro_, data_;
    uint64_t zeros_ = 0, entry_ = 0, thread_alignment_ = 1;
    bool has_entry_ = false;
    std::vector<Function> functions_;
    std::vector<Symbol> symbols_;
    std::vector<Relocation> relocations_, jump_slots_;
    std::vector<Named> modules_, imported_, exported_;
    std::vector<std::string> needed_;
    std::vector<Entry> dynamic_;
    WrittenImage::Part thread_template_, parameters_;
    WrittenImage out_;
};

// The same executable inside a SELF: a table of pieces, two for each segment (its signature, here zeros, and its bytes), the ELF's headers, the pieces. `encrypted` and `compressed`
// mark the piece of that program header so; its bytes stay as they are.
struct SelfOptions { int encrypted = -1, compressed = -1; };
inline Bytes self_of(const Bytes& elf, SelfOptions options = {}) {
    struct Piece { uint64_t flags, from, bytes; };
    std::vector<Piece> pieces;
    const unsigned count = get<uint16_t>(elf, 0x38);
    for (unsigned i = 0; i < count; ++i) {
        const uint64_t at = 0x40 + i * 0x38, bytes = get<uint64_t>(elf, at + 0x20);
        const uint32_t type = get<uint32_t>(elf, at);
        if (!bytes || (type != 1 && type != 0x61000010 && type != 0x61000000)) continue;
        const uint64_t number = pieces.size();
        pieces.push_back({4 | 1u << 16 | (number + 1) << 20, 0, (bytes + 0x3FFF) / 0x4000 * 0x20});       // signed, digests, of the next piece
        pieces.push_back({4 | 2u << 12 | 1u << 11 | uint64_t(i) << 20 | (int(i) == options.encrypted ? 2 : 0) | (int(i) == options.compressed ? 8 : 0), get<uint64_t>(elf, at + 8), bytes});
    }
    const uint64_t table = 0x20, inner = table + pieces.size() * 0x20, headers = 0x40 + count * 0x38;
    Bytes f(inner);
    f.insert(f.end(), elf.begin(), elf.begin() + static_cast<std::ptrdiff_t>(headers));
    f.resize((f.size() + 15) / 16 * 16);
    const uint64_t identity[8] = {0x3100000000000002, 1};                                 // who may run it, the kind of program, versions, digest
    for (const uint64_t v : identity) append(f, v);
    const size_t header_bytes = f.size();
    for (size_t i = 0; i < pieces.size(); ++i) {
        f.resize((f.size() + 15) / 16 * 16);
        const Piece& p = pieces[i];
        const uint64_t entry[4] = {p.flags, f.size(), p.bytes, p.bytes};
        std::memcpy(f.data() + table + i * 0x20, entry, sizeof entry);
        if (i % 2) f.insert(f.end(), elf.begin() + static_cast<std::ptrdiff_t>(p.from), elf.begin() + static_cast<std::ptrdiff_t>(p.from + p.bytes));
        else f.resize(f.size() + size_t(p.bytes));
    }
    const uint8_t start[12] = {0x4F, 0x15, 0x3D, 0x1D, 0, 1, 1, 0x12, 1, 1, 0, 0};
    std::memcpy(f.data(), start, sizeof start);
    put(f, 12, uint16_t(header_bytes));
    put(f, 16, uint32_t(f.size()));
    put(f, 24, uint16_t(pieces.size()));
    put(f, 26, uint16_t(0x22));
    return f;
}

}  // namespace nue::ps4test
