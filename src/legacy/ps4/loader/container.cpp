// The headers of an executable (container.hpp). A SELF is a table of pieces, then the headers of the ELF in the clear, then the pieces. The offsets in the ELF's headers are
// those of the ELF it was made from: a piece marked `blocked` has the bytes of one of its program headers. The other pieces are signatures.
#include "container.hpp"

namespace nue::legacy::ps4::loader {
namespace {

constexpr uint32_t kPackageMagic = 0x544E437F;         // "\x7FCNT"
constexpr uint8_t k64Bits = 2, kLittleEndian = 1;

bool read_self(Container& c, std::string& error) {
    SelfHeader h;
    if (!c.file.read(0, h)) return fail(error, c.name, "cut inside the header of the SELF");
    if (h.endian != kLittleEndian) return fail(error, c.name, "a SELF of another console (byte order %u)", unsigned(h.endian));
    c.self = true;
    c.elf = sizeof h + uint64_t(h.segment_count) * sizeof(SelfSegment);
    if (!c.file.has(0, c.elf)) return fail(error, c.name, "cut inside the table of the SELF's %u segments", unsigned(h.segment_count));
    c.pieces.resize(h.segment_count);
    for (size_t i = 0; i < c.pieces.size(); ++i) {
        SelfSegment& s = c.pieces[i];
        c.file.read(sizeof h + i * sizeof s, s);
        if (!s.blocked() || !(s.encrypted() || s.compressed())) continue;
        error = c.name + (s.encrypted() ? " is encrypted: give the decrypted file" : " is compressed: give the file as the console has it in memory, decrypted and unpacked");
        return false;
    }
    return true;
}

bool read_elf(Container& c, std::string& error) {
    if (!c.file.has(c.elf, sizeof(FileHeader))) return fail(error, c.name, "cut inside the header of the ELF");
    c.file.read(c.elf, c.header);
    const FileHeader& h = c.header;
    if (h.magic != kElfMagic) return fail(error, c.name, c.self ? "a SELF without an ELF in it" : "neither an ELF nor a SELF");
    if (h.bits != k64Bits || h.endian != kLittleEndian || h.machine != kMachineX64) return fail(error, c.name, "an executable for another machine (number %u), not x86-64", unsigned(h.machine));
    if (h.os_abi != kOsAbiFreeBsd) return fail(error, c.name, "an executable of another system (number %u), not of PlayStation 4", unsigned(h.os_abi));
    if (h.type == kTypeStubLibrary) return fail(error, c.name, "a library of stubs from the SDK: there is no code in it");
    if (h.type != kTypeExec && h.type != kTypeReplayExec && h.type != kTypeDynamicExec && h.type != kTypeDynamic)
        return fail(error, c.name, "an ELF of type 0x%x, which is none of PlayStation 4's: it has not been converted for the console", unsigned(h.type));
    if (!h.program_header_count) return fail(error, c.name, "no program headers");
    if (h.program_header_size != sizeof(ProgramHeader)) return fail(error, c.name, "program headers of %u bytes, not %zu", unsigned(h.program_header_size), sizeof(ProgramHeader));
    const uint64_t bytes = uint64_t(h.program_header_count) * sizeof(ProgramHeader);
    if (h.program_headers > c.file.data.size() || !c.file.has(c.elf + h.program_headers, bytes))
        return fail(error, c.name, "its %u program headers are outside the file", unsigned(h.program_header_count));
    c.headers.resize(h.program_header_count);
    for (size_t i = 0; i < c.headers.size(); ++i) c.file.read(c.elf + h.program_headers + i * sizeof(ProgramHeader), c.headers[i]);
    return true;
}

}  // namespace

uint64_t Container::locate(uint64_t elf_offset, uint64_t bytes) const {
    if (!self) return file.has(elf_offset, bytes) ? elf_offset : kNowhere;
    for (const SelfSegment& piece : pieces) {
        if (!piece.blocked() || piece.encrypted() || piece.compressed() || piece.id() >= headers.size()) continue;
        const ProgramHeader& h = headers[piece.id()];
        if (elf_offset < h.offset || elf_offset - h.offset >= h.file_bytes) continue;
        const uint64_t within = elf_offset - h.offset;
        if (bytes > h.file_bytes - within || within > piece.file_bytes || bytes > piece.file_bytes - within) continue;
        if (file.has(piece.offset, within + bytes)) return piece.offset + within;
    }
    // the headers are in the clear, at the same distance from each other
    const uint64_t table = uint64_t(header.program_header_count) * sizeof(ProgramHeader);
    if (elf_offset <= sizeof header && bytes <= sizeof header - elf_offset) return elf + elf_offset;
    if (elf_offset >= header.program_headers && elf_offset - header.program_headers <= table && bytes <= table - (elf_offset - header.program_headers)) return elf + elf_offset;
    return kNowhere;
}

bool open_container(std::span<const uint8_t> file, const char* path, Container& out, std::string& error) {
    out = {};
    out.name = path && *path ? path : "the file";
    out.file = {file};
    uint32_t magic = 0;
    if (!out.file.read(0, magic)) return fail(error, out.name, "too short to be an executable");
    if (magic == kPackageMagic) return fail(error, out.name, "a package: give the files that are in it, decrypted");
    if (magic == kSelfMagic && !read_self(out, error)) return false;
    return read_elf(out, error);
}

}  // namespace nue::legacy::ps4::loader
