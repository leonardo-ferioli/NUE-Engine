// Nintendo DS card images: header, the two programs with their auto-load blocks, overlays, the file system. Encrypted secure areas are refused: decrypt the image with
// the tool that dumped it.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <optional>

namespace nue::legacy::nds {

struct ProgramHeader { uint32_t rom = 0, entry = 0, address = 0, size = 0, autoload_hook = 0; };
struct AutoloadBlock { uint32_t address = 0, size = 0, zero = 0, offset = 0; std::vector<uint32_t> initializers; };          // `offset`: in the decompressed program
struct Overlay {
    uint32_t id = 0, address = 0, size = 0, zero = 0, initializers_begin = 0, initializers_end = 0, file = 0;
    bool compressed = false, authenticated = false;
    std::vector<uint8_t> bytes;                 // decompressed
};
struct CardFile { std::string path; uint32_t rom = 0, size = 0; };                          // by its number in the allocation table; path "" for overlays

struct Card {
    std::string title, code, maker;
    uint8_t version = 0, unit = 0;
    bool header_crc_ok = true, logo_crc_ok = true;                                          // worth a line in the log, no more
    uint32_t secure_area_crc = 0, header_size = 0, used_size = 0;
    ProgramHeader arm9, arm7;
    std::vector<uint8_t> arm9_bytes, arm7_bytes;                                            // decompressed, as they are at their addresses
    std::vector<AutoloadBlock> arm9_autoload, arm7_autoload;
    std::vector<Overlay> arm9_overlays, arm7_overlays;
    std::vector<CardFile> files;
    std::span<const uint8_t> image;             // what read_card() was given
};
// `image` must stay while the card is used.
std::optional<Card> read_card(std::span<const uint8_t> image, std::string* error);

std::vector<std::vector<uint32_t>> overlay_groups(std::span<const Overlay> overlays);       // the numbers of those that share addresses
std::optional<std::vector<uint8_t>> decompress_backward(std::span<const uint8_t> bytes, std::string* error);         // nue_legacy/handheld does it
uint16_t crc16(std::span<const uint8_t> bytes, uint16_t start = 0xFFFF);

// The programs for the recompiler: "<name>_arm9", "<name>_arm7", "<name>_arm9_ov029" ... `map`: the folder of ds-decomp's symbols.txt files, or empty.
std::vector<arm::Program> to_programs(const Card& card, const std::string& name, const std::filesystem::path& map, std::string* error);

}  // namespace nue::legacy::nds
