// A disc as the game's own code reads it: bytes at an offset, and a file system table in memory. The files come from an extracted disc (sys/boot.bin, sys/bi2.bin,
// sys/main.dol, sys/fst.bin, files/...) in NUE's virtual file system, or for GameCube from a plain image. Encrypted images are not read: they need keys.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::dol {

struct FstEntry { bool directory = false; std::string name; uint64_t offset = 0; uint32_t size = 0; uint32_t parent = 0, next = 0; };       // offsets in bytes on both consoles
bool parse_fst(std::span<const uint8_t> table, unsigned offset_shift, std::vector<FstEntry>& out, std::string* error);    // shift: 0 GameCube, 2 Wii
std::vector<uint8_t> write_fst(std::span<const FstEntry> entries, unsigned offset_shift);
int32_t find_entry(std::span<const FstEntry> entries, std::string_view path);        // -1: none. Case does not count, as in the console's library

struct DiscHeader { char game[5] = {}, maker[3] = {}; uint8_t disc = 0, version = 0, streaming = 0, stream_buffer = 0; std::string title; uint32_t dol_offset = 0, fst_offset = 0, fst_size = 0, fst_max_size = 0; };
bool parse_disc_header(std::span<const uint8_t> boot, DiscHeader& header, std::string* error);

class Disc {
public:
    virtual ~Disc() = default;
    virtual bool read(uint64_t offset, std::span<uint8_t> to) = 0;                    // from any thread. false: outside the disc, or the host could not read
    virtual std::span<const uint8_t> boot() const = 0;                                // boot.bin, 0x440 bytes
    virtual std::span<const uint8_t> bi2() const = 0;                                 // 0x2000 bytes
    virtual std::span<const uint8_t> fst() const = 0;                                 // as the game must find it in memory: its offsets are those of read()
    virtual std::span<const uint8_t> dol() const = 0;
};
// `root`: a folder of NUE's virtual file system. Without sys/fst.bin a table is made for what files/ holds.
std::unique_ptr<Disc> open_folder(const std::string& root, unsigned offset_shift, std::string* error);
std::unique_ptr<Disc> open_image(const std::string& path, std::string* error);        // GameCube only

}  // namespace nue::legacy::dol
