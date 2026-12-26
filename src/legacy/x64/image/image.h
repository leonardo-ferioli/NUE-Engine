// An executable as nue_x64_recomp sees it: the image as a loader would map it, and the tables the analysis starts from. These are the tool's own readers; the
// loader that runs with a game is the console's (src/legacy/ps4/loader, src/legacy/xone/loader) and shares no code with them.
//
// Everything is an RVA: an offset from the start of the mapped image. Nothing here runs or decrypts anything; an encrypted file is refused with its name.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace nue::x64recomp {

inline constexpr uint64_t kNone = ~0ull;

enum class ImageFormat : uint8_t { Raw, Pe, Elf };
enum class Abi : uint8_t { Win64, SysV };                    // as nue::legacy::x64::Abi

struct Extent { uint64_t begin = 0, end = 0; };              // [begin, end)

struct Section {
    std::string name;
    uint64_t rva = 0, size = 0;
    bool read = true, write = false, execute = false;
};

struct Import {
    uint64_t slot = 0;               // the 8 bytes the loader fills: an import address table entry, a GOT entry
    std::string library;             // PE: "kernelx.dll". ELF of PlayStation 4: the library's name ("libkernel"); the module's in `module`
    std::string module;
    std::string name;                // PE: the name, or "#23" for an ordinal. PlayStation 4: the 11 characters of the NID
    bool function = true;            // false: a data import
};
struct Export { uint64_t rva = 0; std::string name; bool function = true; };

// A place of 8 bytes that a relocation fills with an address inside the image: vtables, callback tables, pointers to functions.
struct PointerSlot { uint64_t slot = 0, target = 0; };

// A function as the unwind data describes it. PE: an entry of .pdata. ELF: a frame description entry of .eh_frame.
struct UnwindFunction {
    Extent extent;
    uint64_t handler_data = kNone;   // PE: RVA of the UNWIND_INFO. ELF: RVA of the language-specific data area, when there is one
    bool fragment = false;           // PE: an entry chained to another; it is a part of that function (a cold block), not a function
    uint64_t parent = kNone;         // of a fragment: where the function starts that it belongs to
};

// An address inside a function that control reaches without a jump of that function: the dispatch at the top of the generated function has a case for it.
struct ResumePoint {
    enum Kind : uint8_t { LandingPad, CatchContinuation, SetjmpReturn, Listed };
    uint64_t rva = 0;
    Kind kind = Listed;
};

struct Image {
    std::string name;                // --name: the prefix of every generated symbol
    std::string path;
    ImageFormat format = ImageFormat::Raw;
    Abi abi = Abi::SysV;
    uint64_t preferred_base = 0;     // the address the file was linked for; an address in the file minus this is an RVA
    bool relocatable = true;         // false: the image only works at preferred_base (ET_SCE_EXEC)
    std::vector<uint8_t> memory;     // the image as mapped, before relocations: byte i is RVA i
    std::vector<Section> sections;   // sorted by rva
    uint64_t entry = kNone;
    std::vector<uint64_t> initializers;        // DT_INIT, the init and fini arrays, TLS callbacks
    std::vector<Export> exports;
    std::vector<Import> imports;               // sorted by slot
    std::vector<PointerSlot> pointers;         // sorted by slot
    std::vector<UnwindFunction> unwind;        // sorted by extent.begin
    std::vector<ResumePoint> resume_points;    // what the unwind data names: landing pads (ELF), catch continuations (PE)
    uint64_t tls_template = kNone;             // RVA of the thread-local template, for reference in messages

    const Section* section_of(uint64_t rva) const {
        for (const Section& s : sections)
            if (rva - s.rva < s.size) return &s;
        return nullptr;
    }
    bool executable(uint64_t rva) const { const Section* s = section_of(rva); return s && s->execute; }
    bool writable(uint64_t rva) const { const Section* s = section_of(rva); return s && s->write; }
    bool inside(uint64_t rva, uint64_t bytes = 1) const { return rva <= memory.size() && bytes <= memory.size() - rva; }
    template <class T> bool read(uint64_t rva, T& out) const {
        if (!inside(rva, sizeof(T))) return false;
        std::memcpy(&out, memory.data() + rva, sizeof(T));
        return true;
    }
    const Import* import_at(uint64_t slot) const {
        for (const Import& i : imports)
            if (i.slot == slot) return &i;
        return nullptr;
    }
};

// Readers. Each answers false with `error` set when the file is not of its format or is damaged. None of them writes outside `out`.
bool read_file(const std::string& path, std::vector<uint8_t>& out, std::string& error);                 // image/file.cpp
bool read_image(const std::string& path, bool raw, Image& out, std::string& error);                     // image/file.cpp: by the file's first bytes, or read_raw
bool read_pe(const std::vector<uint8_t>& file, Image& out, std::string& error);                         // image/pe.cpp, with .pdata from image/pdata.cpp
bool read_elf(const std::vector<uint8_t>& file, Image& out, std::string& error);                        // image/elf.cpp: plain ELF64, or a SELF whose segments are plain
bool read_raw(const std::vector<uint8_t>& file, Image& out, std::string& error);                        // image/raw.cpp: one executable section, for tests

// Unwind data, called by the readers above.
bool read_pdata(Image& image, uint64_t pdata_rva, uint64_t pdata_bytes, std::string& error);            // image/pdata.cpp: functions, fragments, catch continuations
bool read_eh_frame(Image& image, uint64_t eh_frame_hdr_rva, uint64_t eh_frame_hdr_bytes, std::string& error);   // image/eh_frame.cpp: FDEs and landing pads

}  // namespace nue::x64recomp
