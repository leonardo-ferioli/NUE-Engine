// PS-X EXE: 2048 bytes of header, of which the kernel uses eleven words, and the image. The kernel copies the image to its address, clears the range that the header names, sets $gp and $sp when they are not 0
// and calls the entry point with two arguments (1 and 0). Nothing in it is relocated: the file is linked for its address.
#include "nue_legacy/ps1/loader/exe.hpp"

#include "nue_legacy/mips/endian.hpp"
#include "nue_legacy/ps1/ps1.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace nue::legacy::ps1 {

namespace {
bool refuse(std::string* error, const char* format, ...) {
    char text[256];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    if (error) *error = text;
    return false;
}

// In one of the three views of the console's 2 MiB. The kernel's own 64 KiB count as RAM here: small programs are loaded there.
bool in_ram(uint32_t address, uint32_t bytes) {
    const uint32_t view = address & ~0x1FFFFFFFu;
    return (view == 0 || view == 0x80000000u || view == 0xA0000000u) && uint64_t(Memory::fold(address)) + bytes <= kRamBytes;
}
}  // namespace

bool parse_exe(std::span<const uint8_t> file, Exe* out, std::string* error) {
    if (file.size() < 8 || (std::memcmp(file.data(), "PS-X EXE", 8) && std::memcmp(file.data(), "PS-X EXR", 8))) return refuse(error, "not a PS-X EXE");
    if (!std::memcmp(file.data(), "PS-X EXR", 8)) return refuse(error, "a PS-X EXR, which can be loaded anywhere: the console's kernel does not load these, only programs of the development kit do");
    if (file.size() < kExeHeader) return refuse(error, "a PS-X EXE of %zu bytes, shorter than its header of %u", file.size(), kExeHeader);
    const auto word = [&](size_t at) { return mips::load_guest<uint32_t, false>(file.data() + at); };
    Exe exe;
    exe.pc = word(0x10);
    exe.gp = word(0x14);
    exe.address = word(0x18);
    exe.size = word(0x1C);                                                   // 0x20 and 0x24 name a second section that no kernel loads
    exe.zero_address = word(0x28);
    exe.zero_size = word(0x2C);
    exe.stack = word(0x30);
    exe.stack_offset = word(0x34);                                           // 0x4C on: a text about the region, which nobody checks
    if (!exe.size) return refuse(error, "a PS-X EXE without an image");
    if (exe.size > file.size() - kExeHeader) return refuse(error, "the image of this PS-X EXE has %u bytes and the file only %zu after the header", exe.size, file.size() - kExeHeader);
    if (exe.address & 3) return refuse(error, "the image of this PS-X EXE goes to %08X, which is not the address of an instruction", exe.address);
    if (!in_ram(exe.address, exe.size)) return refuse(error, "the image of this PS-X EXE goes to %08X and has %u bytes: outside the console's 2 MiB of memory", exe.address, exe.size);
    if (exe.zero_size && !in_ram(exe.zero_address, exe.zero_size)) return refuse(error, "this PS-X EXE clears %u bytes at %08X: outside the console's 2 MiB of memory", exe.zero_size, exe.zero_address);
    if ((exe.pc & 3) || !in_ram(exe.pc, 4) || Memory::fold(exe.pc) - Memory::fold(exe.address) >= exe.size)
        return refuse(error, "this PS-X EXE starts at %08X, which is not in its image (%08X, %u bytes)", exe.pc, exe.address, exe.size);
    exe.image = file.subspan(kExeHeader, exe.size);
    if (out) *out = exe;
    return true;
}

void place_exe(const Exe& exe, uint8_t* ram) {
    std::memcpy(ram + Memory::fold(exe.address), exe.image.data(), exe.image.size());
    if (exe.zero_size) std::memset(ram + Memory::fold(exe.zero_address), 0, exe.zero_size);
}

// The section holds what memory holds after place_exe, because the bridge recognises code by the hash of its bytes: where the zero range begins inside the image, those bytes are zeros already. The rest of that
// range is not in the section: it is the program's to write, and nothing tells the recompiler more about it than the addresses in the code do.
mips::Program program_from_exe(const Exe& exe, const std::string& name) {
    mips::Program p;
    p.profile = mips::Profile::r3000a;
    p.name = name;
    p.entry = exe.pc;
    p.gp = exe.gp;
    mips::ProgramSection s;
    s.name = name;
    s.address = (exe.pc & ~0x1FFFFFFFu) | Memory::fold(exe.address);         // in the view that the program runs in: `jal` keeps the upper bits of the address it is at
    s.size = uint32_t(exe.image.size());
    s.bytes.assign(exe.image.begin(), exe.image.end());
    s.code = s.writable = true;
    if (exe.zero_size) {
        const uint32_t begin = Memory::fold(s.address), end = begin + s.size;
        const uint32_t from = std::max(begin, Memory::fold(exe.zero_address)), to = std::min(end, Memory::fold(exe.zero_address) + exe.zero_size);
        if (from < to) std::fill(s.bytes.begin() + (from - begin), s.bytes.begin() + (to - begin), uint8_t(0));
    }
    p.sections.push_back(std::move(s));
    return p;
}

}  // namespace nue::legacy::ps1
