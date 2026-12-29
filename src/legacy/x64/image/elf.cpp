// The executables of PlayStation 4: an ELF64 with tables of the console's own, plain or inside a SELF whose segments are plain (image.h).
//
// The image is mapped as the console maps it, for the address it was linked for: nothing is relocated and no import is bound. Where a relocation will write an
// address of the image there is a pointer slot, where it will write one of another image an import. Every number of the file is checked before it is used: a
// damaged file is an error that says what is wrong and where. The functions come last, from .eh_frame (eh_frame.cpp).
#include "dwarf.h"
#include "pe.h"                                            // damaged()

#include "nue_legacy/ps4/bridge/nid.hpp"
#include "nue_legacy/ps4/loader/elf.hpp"

#include <algorithm>
#include <map>
#include <new>
#include <string_view>
#include <utility>

namespace nue::x64recomp {
namespace {

using namespace nue::legacy::ps4::loader;                  // the numbers and structures of the format; nothing of the loader's code

constexpr uint64_t kPage = 0x4000;                         // the console's; loaded segments start on one
constexpr uint64_t kLargestSegment = 0x7FFFFFFF;           // the console takes none larger
constexpr uint64_t kLargestImage = 0x80000000;             // no further does code reach its data
constexpr uint8_t kLocal = 0;                              // a symbol's binding
constexpr uint8_t kVariable = 1, kThreadVariable = 6;      // and types
constexpr uint16_t kNumber = 0xFFF1;                       // the section of a symbol whose value is no address

// The tags of an ordinary ELF. The console knows those of sizes and kinds; its tables have tags of their own.
enum OrdinaryTag : int64_t {
    kJumpRelocationBytes = 2, kHash = 4, kStrings = 5, kSymbols = 6, kRelocations = 7, kRelocationBytes = 8, kRelocationEntry = 9, kStringBytes = 10,
    kSymbolEntry = 11, kPltRelocationType = 20, kJumpRelocations = 23,
};

// The files have a hash in place of the name of an import. These are the names that say something to the analysis: what never comes back, and what comes back
// twice (analyse/noreturn.cpp, analyse/blocks.cpp).
constexpr const char* kKnown[] = {
    "abort", "exit", "_exit", "_Exit", "quick_exit", "pthread_exit", "scePthreadExit", "thr_exit", "longjmp", "_longjmp", "siglongjmp", "__cxa_throw",
    "__cxa_rethrow", "__cxa_bad_cast", "__cxa_bad_typeid", "__cxa_pure_virtual", "__cxa_deleted_virtual", "__cxa_call_unexpected",
    "__cxa_throw_bad_array_new_length", "_Unwind_Resume", "_Unwind_Resume_or_Rethrow", "__stack_chk_fail", "__assert_fail", "__assert", "__assert13",
    "_ZSt9terminatev", "_ZSt10unexpectedv", "_ZSt11_Xbad_allocv", "_ZSt14_Xlength_errorPKc", "_ZSt14_Xout_of_rangePKc", "_ZSt18_Xinvalid_argumentPKc",
    "setjmp", "_setjmp", "sigsetjmp", "__sigsetjmp", "sceKernelDebugRaiseException", "sceKernelTerminateProcess",
};

const std::string& real_name(const std::string& hash) {
    static const std::map<std::string, std::string> names = [] {
        std::map<std::string, std::string> made;
        for (const char* name : kKnown) made.emplace(std::string_view(nue::legacy::ps4::nid_of(name)), name);
        return made;
    }();
    const auto it = names.find(hash);
    return it == names.end() ? hash : it->second;
}

// The number of a library or module in the name of a symbol, in digits of base 64.
bool number(std::string_view digits, uint16_t& out) {
    constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";
    if (digits.empty() || digits.size() > 3) return false;
    uint32_t v = 0;
    for (const char d : digits) {
        const size_t at = kDigits.find(d);
        if (at == kDigits.npos) return false;
        v = v << 6 | static_cast<uint32_t>(at);
    }
    out = static_cast<uint16_t>(v);
    return v <= 0xFFFF;
}

using Names = std::map<uint16_t, std::string>;             // of libraries or modules, by number
const std::string* find(const Names& names, std::string_view digits) {
    uint16_t id = 0;
    if (!number(digits, id)) return nullptr;
    const auto it = names.find(id);
    return it == names.end() ? nullptr : &it->second;
}

class Reader {
public:
    Reader(const std::vector<uint8_t>& file, Image& image, std::string& error) : file_(file), image_(image), error_(error) {}

    bool run() {
        image_.format = ImageFormat::Elf;
        image_.abi = Abi::SysV;
        return container() && headers() && segments() && thread_local_storage() && dynamic() && symbols() && relocations() && starts() && unwind_data();
    }

private:
    struct Symbol {
        std::string name;                                  // the 11 characters
        const std::string *library = nullptr, *module = nullptr;                            // of an import
        uint64_t value = 0;
        uint8_t type = 0;
        bool own = true;                                   // of this image: defined here, or the symbol number 0, which stands for the image
    };
    struct Table {                                         // in the file data of kDynlibData
        uint64_t offset = 0, bytes = 0;
        bool there = false;
        void place(uint64_t at) { offset = at; there = true; }
    };
    struct Array { uint64_t address = 0, bytes = 0; };
    struct Fill { uint64_t slot, target; const Symbol* import; bool function; };            // what a relocation writes: an address of the image, or an import

    bool bad(const char* what, uint64_t rva = kNone) { return damaged(error_, what, rva); }

    bool has(uint64_t at, uint64_t bytes) const { return at <= file_.size() && bytes <= file_.size() - at; }
    template <class T> bool get(uint64_t at, T& out) const {                                // from the file; Image::read is from the image
        if (!has(at, sizeof out)) return false;
        std::memcpy(&out, file_.data() + at, sizeof out);
        return true;
    }
    bool placed(uint64_t rva, uint64_t bytes) const {      // in one segment
        const Section* s = image_.section_of(rva);
        return s && bytes <= s->size - (rva - s->rva);
    }
    uint64_t rva_of(uint64_t address) const { return address - image_.preferred_base; }

    // ---- headers
    // A SELF is a table of pieces, then the headers of the ELF in the clear, then the pieces: the data of a program header each, or a signature.
    bool container() {
        uint32_t magic = 0;
        if (!get(0, magic)) return bad("the file is too short to be an executable");
        self_ = magic == kSelfMagic;
        if (!self_) return true;
        SelfHeader h{};
        if (!get(0, h)) return bad("the file ends in the header of the SELF");
        if (h.endian != 1) return bad("a SELF of another console");
        elf_ = sizeof h + uint64_t(h.segment_count) * sizeof(SelfSegment);
        for (uint64_t at = sizeof h; at < elf_; at += sizeof(SelfSegment)) {
            SelfSegment s{};
            if (!get(at, s)) return bad("the file ends in the table of the SELF's segments");
            if (!s.blocked()) continue;
            if (s.encrypted() || s.compressed()) {
                error_ = image_.path.empty() ? "the file" : image_.path;
                error_ += s.encrypted() ? " is encrypted: give the decrypted file" : " is compressed: give the decrypted and unpacked file";
                return false;
            }
            pieces_.push_back(s);
        }
        return true;
    }

    bool headers() {
        const FileHeader& h = header_;
        if (!get(elf_, header_)) return bad("the file ends in the header of the ELF");
        if (h.magic != kElfMagic) return bad(self_ ? "a SELF without an ELF in it" : "not an ELF file");
        if (h.bits != 2 || h.endian != 1 || h.machine != kMachineX64) return bad("an executable for another processor, not x86-64");
        if (h.os_abi != kOsAbiFreeBsd) return bad("an executable of another system, not of PlayStation 4");
        if (h.type == kTypeStubLibrary) return bad("a library of stubs from the SDK: there is no code in it");
        if (h.type != kTypeExec && h.type != kTypeReplayExec && h.type != kTypeDynamicExec && h.type != kTypeDynamic)
            return bad("an ELF of a type that PlayStation 4 does not have: it has not been converted for the console");
        if (h.program_header_count == 0) return bad("the ELF has no program headers");
        if (h.program_header_size != sizeof(ProgramHeader)) return bad("the program headers have a size that is not theirs");
        headers_.resize(h.program_header_count);
        const uint64_t bytes = headers_.size() * sizeof(ProgramHeader);
        if (h.program_headers > file_.size() || !has(elf_ + h.program_headers, bytes)) return bad("the program headers are outside the file");
        std::memcpy(headers_.data(), file_.data() + elf_ + h.program_headers, bytes);
        image_.relocatable = h.type != kTypeExec && h.type != kTypeReplayExec;
        return true;
    }

    // Where the bytes at an offset of the ELF are in the file, or kNone. In a SELF the program headers without a piece lie inside one that has it.
    uint64_t locate(uint64_t offset, uint64_t bytes) const {
        if (!self_) return has(offset, bytes) ? offset : kNone;
        for (const SelfSegment& s : pieces_) {
            if (s.id() >= headers_.size() || offset < headers_[s.id()].offset) continue;
            const uint64_t within = offset - headers_[s.id()].offset, there = std::min(headers_[s.id()].file_bytes, s.file_bytes);
            if (within <= there && bytes <= there - within && has(s.offset, within + bytes)) return s.offset + within;
        }
        return kNone;
    }

    bool segments() {
        struct Loaded { const ProgramHeader* header; uint64_t at; };
        std::vector<Loaded> loaded;
        for (const ProgramHeader& h : headers_) {
            const bool load = h.type == kLoad || h.type == kRelro;
            if (!load && h.type != kTls && h.type != kDynamic && h.type != kEhFrameHeader) continue;
            if (h.memory_bytes > kLargestSegment) return bad("a segment is larger than the console takes");
            if (h.file_bytes > h.memory_bytes) return bad("a segment has more bytes in the file than in memory");
            if (!load || h.memory_bytes == 0) continue;
            if (h.vaddr % kPage) return bad("a segment starts inside a page");
            if (h.vaddr > ~0ull - kLargestSegment - kPage) return bad("a segment goes beyond the end of the address space");
            const uint64_t at = h.file_bytes ? locate(h.offset, h.file_bytes) : 0;
            if (at == kNone) return bad("the file does not have all of a segment: it is cut or damaged");
            loaded.push_back({&h, at});
        }
        if (loaded.empty()) return bad("the ELF has nothing to load");
        std::sort(loaded.begin(), loaded.end(), [](const Loaded& a, const Loaded& b) { return a.header->vaddr < b.header->vaddr; });
        const uint64_t base = loaded.front().header->vaddr;
        uint64_t end = 0;
        for (const Loaded& l : loaded) {
            if (l.header->vaddr - base < end) return bad("two segments overlap", l.header->vaddr - base);
            end = l.header->vaddr - base + l.header->memory_bytes;
        }
        const uint64_t extent = (end + kPage - 1) / kPage * kPage;
        if (extent > kLargestImage) return bad("the segments are further apart than code can reach");
        try {
            image_.memory.assign(static_cast<size_t>(extent), 0);
        } catch (const std::bad_alloc&) {
            return bad("there is not enough memory for the image");
        }
        image_.preferred_base = base;
        for (const auto& [h, at] : loaded) {
            const uint64_t rva = rva_of(h->vaddr);
            std::copy_n(file_.data() + at, h->file_bytes, image_.memory.data() + rva);
            // What is read-only once it is relocated is read-only for the program, whatever its flags say.
            const bool execute = (h->flags & kExecute) != 0, write = (h->flags & kWrite) != 0 && h->type != kRelro;
            const char* name = h->type == kRelro ? ".relro" : execute ? ".text" : write ? ".data" : ".rodata";
            image_.sections.push_back({name, rva, h->memory_bytes, (h->flags & kRead) != 0, write, execute});
        }
        return true;
    }

    bool thread_local_storage() {
        for (const ProgramHeader& h : headers_) {
            if (h.type != kTls || h.memory_bytes == 0) continue;
            const uint64_t rva = rva_of(h.vaddr);
            if (h.alignment & (h.alignment - 1)) return bad("the alignment of the thread-local storage is not a power of two", rva);
            if (placed(rva, std::max<uint64_t>(h.file_bytes, 1))) image_.tls_template = rva;
            else if (h.file_bytes) return bad("the template of the thread-local storage is outside the image", rva);
        }
        return true;
    }

    // ---- the dynamic table and what it names
    bool dynamic() {
        const ProgramHeader *list = nullptr, *data = nullptr;
        for (const ProgramHeader& h : headers_) {
            if (h.type == kDynamic && h.file_bytes) list = &h;
            if (h.type == kDynlibData && h.file_bytes) data = &h;
        }
        if (!list) return true;                            // linked at its place, and imports nothing
        if (!data) return bad("the ELF has a dynamic table, and not the tables that it speaks of");
        const uint64_t at = locate(list->offset, list->file_bytes);
        data_ = locate(data->offset, data->file_bytes);
        data_bytes_ = data->file_bytes;
        if (at == kNone || data_ == kNone) return bad("the file does not have all of the dynamic tables: it is cut or damaged");
        DynamicEntry e{};
        for (uint64_t i = 0; list->file_bytes - i >= sizeof e && get(at + i, e) && e.tag != kTagNull; i += sizeof e) entries_.push_back(e);
        return places() && contents();
    }

    bool places() {
        Table hash;
        bool symbol_bytes = false;
        for (const auto& [tag, value] : entries_) {
            switch (tag) {
            case kTagStrings: strings_.place(value); break;
            case kTagStringBytes: case kStringBytes: strings_.bytes = value; break;
            case kTagSymbols: symbol_table_.place(value); break;
            case kTagSymbolBytes: symbol_table_.bytes = value; symbol_bytes = true; break;
            case kTagHash: hash.place(value); break;
            case kTagHashBytes: hash.bytes = value; break;
            case kTagRelocations: relocations_.place(value); break;
            case kTagRelocationBytes: case kRelocationBytes: relocations_.bytes = value; break;
            case kTagJumpRelocations: jump_slots_.place(value); break;
            case kTagJumpRelocationBytes: case kJumpRelocationBytes: jump_slots_.bytes = value; break;
            case kTagRelocationEntry: case kRelocationEntry:
                if (value != sizeof(FileRelocation)) return bad("the relocations have a size that is not theirs");
                break;
            case kTagSymbolEntry: case kSymbolEntry:
                if (value != sizeof(FileSymbol)) return bad("the symbols have a size that is not theirs");
                break;
            case kTagPltRelocationType: case kPltRelocationType:
                if (value != uint64_t(kRelocations)) return bad("the relocations are of the kind without addends, which the console does not have");
                break;
            case kHash: case kStrings: case kSymbols: case kRelocations: case kJumpRelocations:
                return bad("the dynamic table is the one of an ordinary ELF: it has not been converted for the console");
            default: break;
            }
        }
        const auto inside = [&](const Table& t, uint64_t bytes) { return t.offset <= data_bytes_ && bytes <= data_bytes_ - t.offset; };
        if (symbol_table_.there && !symbol_bytes) {        // the hash table counts them too, in its second number
            uint32_t count = 0;
            if (!hash.there || !inside(hash, 8) || !get(data_ + hash.offset + 4, count)) return bad("the ELF has symbols, and nothing that says how many");
            symbol_table_.bytes = uint64_t(count) * sizeof(FileSymbol);
        }
        const struct { const Table& table; uint64_t each; } all[] = {
            {strings_, 1}, {hash, 4}, {symbol_table_, sizeof(FileSymbol)}, {relocations_, sizeof(FileRelocation)}, {jump_slots_, sizeof(FileRelocation)}};
        for (const auto& [table, each] : all) {
            if (table.bytes && !table.there) return bad("the dynamic table has the size of a table and not its place");
            if (table.there && (!inside(table, table.bytes) || table.bytes % each))
                return bad("a table that the dynamic table names is outside the file, or ends in the middle of an entry");
        }
        return true;
    }

    bool text(uint64_t offset, std::string& out) const {
        if (offset >= strings_.bytes) return false;
        const char* begin = reinterpret_cast<const char*>(file_.data() + data_ + strings_.offset + offset);
        const void* end = std::memchr(begin, 0, static_cast<size_t>(strings_.bytes - offset));
        if (end) out.assign(begin, static_cast<const char*>(end));
        return end != nullptr;
    }

    bool contents() {
        Names needed, exported;
        const auto named = [&](Names& names, uint64_t value) {                              // two with one number: the first counts
            std::string name;
            if (!text(packed_name(value), name)) return bad("the name of a library or a module is outside the strings");
            names.emplace(packed_id(value), std::move(name));
            return true;
        };
        for (const auto& [tag, value] : entries_) {
            bool good = true;
            switch (tag) {
            case kTagModuleInfo: good = named(modules_, value); break;
            case kTagNeededModule: good = named(needed, value); break;
            case kTagImportLibrary: good = named(libraries_, value); break;
            case kTagExportLibrary: good = named(exported, value); break;
            case kTagInit: init_ = value; break;
            case kTagFini: fini_ = value; break;
            case kTagPreinitArray: first_array_.address = value; break;
            case kTagPreinitArrayBytes: first_array_.bytes = value; break;
            case kTagInitArray: init_array_.address = value; break;
            case kTagInitArrayBytes: init_array_.bytes = value; break;
            case kTagFiniArray: fini_array_.address = value; break;
            case kTagFiniArrayBytes: fini_array_.bytes = value; break;
            default: break;
            }
            if (!good) return false;
        }
        modules_.insert(needed.begin(), needed.end());     // this module comes first
        libraries_.insert(exported.begin(), exported.end());                                // both kinds share one row of numbers
        return true;
    }

    // ---- symbols and relocations
    // A symbol's name is "hash#library#module": 11 characters made from the real name (nid.hpp) and two numbers.
    bool symbols() {
        symbols_.reserve(static_cast<size_t>(symbol_table_.bytes / sizeof(FileSymbol) + 1));
        for (uint64_t i = 0; i < symbol_table_.bytes; i += sizeof(FileSymbol)) {
            FileSymbol f{};
            Symbol s;
            if (!get(data_ + symbol_table_.offset + i, f) || (f.name && !text(f.name, s.name))) return bad("the name of a symbol is outside the strings");
            const bool defined = f.section != 0;
            s.own = defined || f.info >> 4 == kLocal;
            s.type = f.info & 15;
            s.value = f.value;
            const size_t first = s.name.find('#');
            if (!defined && first != s.name.npos) {
                const std::string_view whole = s.name;
                const size_t second = whole.find('#', first + 1);
                if (second != whole.npos) {
                    s.library = find(libraries_, whole.substr(first + 1, second - first - 1));
                    s.module = find(modules_, whole.substr(second + 1));
                }
                if (!s.library || !s.module) { error_ = "the import " + s.name + " is of a library or a module that the file does not name"; return false; }
            }
            if (first != s.name.npos) s.name.resize(first);
            if (defined && f.info >> 4 != kLocal && !s.name.empty()) add_export(s, f.section);
            symbols_.push_back(std::move(s));
        }
        if (symbols_.empty()) symbols_.emplace_back();     // relocations without a symbol name number 0
        return true;
    }

    void add_export(const Symbol& s, uint16_t section) {
        const uint64_t rva = rva_of(s.value);
        const bool place = s.type != kThreadVariable && section != kNumber && image_.section_of(rva);              // the others have no address here
        image_.exports.push_back({place ? rva : kNone, s.name, place && s.type != kVariable && image_.executable(rva)});
    }

    bool relocations() {
        std::vector<Fill> fills;
        for (const Table* table : {&relocations_, &jump_slots_}) {
            for (uint64_t i = 0; i < table->bytes; i += sizeof(FileRelocation)) {
                FileRelocation r{};
                if (!get(data_ + table->offset + i, r) || r.symbol >= symbols_.size())
                    return bad("a relocation names a symbol that the file does not have", rva_of(r.offset));
                if (!relocation(r, symbols_[r.symbol], fills)) return false;
            }
        }
        std::stable_sort(fills.begin(), fills.end(), [](const Fill& a, const Fill& b) { return a.slot < b.slot; });
        for (size_t i = 0; i < fills.size(); ++i) {
            const Fill& f = fills[i];
            if (i + 1 < fills.size()) {
                if (fills[i + 1].slot == f.slot) continue;                                  // written again: the last one counts
                if (fills[i + 1].slot < f.slot + 8) return bad("two relocations share some of their bytes", fills[i + 1].slot);
            }
            if (const Symbol* s = f.import) {
                const std::string none;
                image_.imports.push_back({f.slot, s->library ? *s->library : none, s->module ? *s->module : none, real_name(s->name), f.function});
            } else if (f.target < image_.memory.size()) {  // the end of the image is no place in it
                image_.pointers.push_back({f.slot, f.target});
            }
        }
        return true;
    }

    bool relocation(const FileRelocation& r, const Symbol& s, std::vector<Fill>& fills) {
        const uint64_t slot = rva_of(r.offset);
        uint64_t bytes = 8;
        bool address = false;                              // else a distance, or a number for thread-local storage: nothing the analysis follows
        switch (r.type) {
        case kRelocationNone: return true;
        case kRelocation64: case kRelocationGlobalData: case kRelocationJumpSlot: case kRelocationRelative: address = true; break;
        case kRelocationTlsModule64: case kRelocationTlsOffset64: case kRelocationThreadOffset64: break;
        case kRelocationPc32: case kRelocationTlsOffset32: case kRelocationThreadOffset32: bytes = 4; break;
        case kRelocationCopy: return bad("a relocation copies a variable of another image into this one (R_X86_64_COPY), which the console does not do", slot);
        default: return bad("a relocation is of a type that the console does not have", slot);
        }
        if (!placed(slot, bytes)) return bad("a relocation is outside the image", slot);
        if (!address) return true;
        const uint64_t addend = r.type == kRelocationGlobalData ? 0 : static_cast<uint64_t>(r.addend);             // the console ignores it there
        if (r.type != kRelocationRelative && !s.own) {
            const bool function = r.type == kRelocationJumpSlot || (s.type != kVariable && s.type != kThreadVariable && addend == 0);
            fills.push_back({slot, kNone, &s, function});
            return true;
        }
        const uint64_t target = rva_of((r.type == kRelocationRelative ? 0 : s.value) + addend);
        if (target > image_.memory.size()) return bad("a relocation points outside the image", slot);
        fills.push_back({slot, target, nullptr, false});
        return true;
    }

    // ---- where the console calls the image
    bool starts() {
        const uint64_t entry = rva_of(header_.entry);
        const bool program = header_.type != kTypeDynamic;
        if (image_.executable(entry) && (program || header_.entry != 0)) image_.entry = entry;
        else if (program) return bad("the entry point is not in the code", entry);
        return array(first_array_) && function(init_) && array(init_array_) && function(fini_) && array(fini_array_);
    }
    bool function(uint64_t address) {
        if (address == kNone) return true;
        const uint64_t rva = rva_of(address);
        if (image_.executable(rva)) image_.initializers.push_back(rva);
        else if (address != 0) return bad("the function that starts or stops the module is not in the code", rva);      // 0 where there is no code: none
        return true;
    }
    bool array(const Array& a) {
        if (a.bytes == 0) return true;
        const uint64_t begin = rva_of(a.address);
        if (a.bytes % 8 || !placed(begin, a.bytes)) return bad("a table of constructors or destructors is outside the image", begin);
        for (uint64_t slot = begin; slot < begin + a.bytes; slot += 8) {
            const uint64_t rva = address_in(image_, slot);
            if (rva == kNone || rva + image_.preferred_base == ~0ull) continue;             // 0 and -1 stand for nothing
            if (!image_.executable(rva)) return bad("a constructor or destructor is not in the code", slot);
            image_.initializers.push_back(rva);
        }
        return true;
    }

    bool unwind_data() {
        uint64_t rva = kNone, bytes = 0;
        for (const ProgramHeader& h : headers_) if (h.type == kEhFrameHeader && h.memory_bytes) { rva = rva_of(h.vaddr); bytes = h.memory_bytes; }
        if (rva != kNone && !placed(rva, bytes)) return bad("the header of the unwind data is outside the image", rva);
        return read_eh_frame(image_, rva, bytes, error_);
    }

    const std::vector<uint8_t>& file_;
    Image& image_;
    std::string& error_;
    bool self_ = false;
    uint64_t elf_ = 0;                                     // where the ELF's headers are in the file
    std::vector<SelfSegment> pieces_;
    FileHeader header_{};
    std::vector<ProgramHeader> headers_;
    uint64_t data_ = 0, data_bytes_ = 0;                   // in the file: strings, symbols, relocations
    std::vector<DynamicEntry> entries_;
    Table strings_, symbol_table_, relocations_, jump_slots_;
    Names modules_, libraries_;
    uint64_t init_ = kNone, fini_ = kNone;                 // addresses, as everything in the dynamic table
    Array first_array_, init_array_, fini_array_;
    std::vector<Symbol> symbols_;
};

}  // namespace

bool read_elf(const std::vector<uint8_t>& file, Image& out, std::string& error) { return Reader(file, out, error).run(); }

}  // namespace nue::x64recomp
