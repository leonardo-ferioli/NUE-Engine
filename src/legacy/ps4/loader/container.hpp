// The ELF of an executable in its file: as it is, or in the pieces of a SELF.
#pragma once
#include "bytes.hpp"
#include "nue_legacy/ps4/loader/elf.hpp"

#include <vector>

namespace nue::legacy::ps4::loader {

struct Container {
    std::string name;                                  // for messages
    Bytes file;
    bool self = false;
    uint64_t elf = 0;                                  // where the ELF's header is in the file
    FileHeader header{};
    std::vector<ProgramHeader> headers;
    std::vector<SelfSegment> pieces;

    // Where `bytes` bytes of the ELF from `elf_offset` on are in the file, all of them in one piece. kNowhere: the file does not have them.
    uint64_t locate(uint64_t elf_offset, uint64_t bytes) const;
};

// Reads the headers. False with `error`: not an executable of this console, one that is encrypted or compressed, or a file cut before the end of its headers.
bool open_container(std::span<const uint8_t> file, const char* path, Container& out, std::string& error);

}  // namespace nue::legacy::ps4::loader
