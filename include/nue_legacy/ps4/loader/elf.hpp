// The structures of PlayStation 4 executables as they are in the file: ELF64 with the console's own types and tags, and the SELF container around it. All little-endian.
// Written from the public descriptions of the format; docs/THIRD_PARTY_PS4.md says which were read.
#pragma once
#include <cstdint>

namespace nue::legacy::ps4::loader {

inline constexpr uint32_t kElfMagic = 0x464C457F, kSelfMagic = 0x1D3D154F;
inline constexpr uint16_t kMachineX64 = 62;
inline constexpr uint8_t kOsAbiFreeBsd = 9;

enum FileType : uint16_t { kTypeExec = 0xFE00, kTypeReplayExec = 0xFE01, kTypeStubLibrary = 0xFE0C, kTypeDynamicExec = 0xFE10, kTypeDynamic = 0xFE18 };
enum SegmentType : uint32_t {
    kLoad = 1, kDynamic = 2, kInterpreter = 3, kNote = 4, kTls = 7, kEhFrameHeader = 0x6474E550, kStack = 0x6474E551, kDynlibData = 0x61000000, kProcessParam = 0x61000001,
    kModuleParam = 0x61000002, kRelro = 0x61000010, kComment = 0x6FFFFF00, kLibraryVersion = 0x6FFFFF01,
};
enum SegmentFlag : uint32_t { kExecute = 1, kWrite = 2, kRead = 4 };

struct FileHeader {                      // Elf64_Ehdr
    uint32_t magic; uint8_t bits, endian, version, os_abi, abi_version, padding[7];
    uint16_t type, machine; uint32_t file_version; uint64_t entry, program_headers, section_headers; uint32_t flags;
    uint16_t header_size, program_header_size, program_header_count, section_header_size, section_header_count, section_names;
};
static_assert(sizeof(FileHeader) == 0x40);
struct ProgramHeader { uint32_t type, flags; uint64_t offset, vaddr, paddr, file_bytes, memory_bytes, alignment; };
static_assert(sizeof(ProgramHeader) == 0x38);
struct FileSymbol { uint32_t name; uint8_t info, other; uint16_t section; uint64_t value, size; };
static_assert(sizeof(FileSymbol) == 0x18);
struct FileRelocation { uint64_t offset; uint32_t type, symbol; int64_t addend; };
static_assert(sizeof(FileRelocation) == 0x18);
struct DynamicEntry { int64_t tag; uint64_t value; };

enum DynamicTag : int64_t {              // tables of the console are at offsets into the file data of kDynlibData
    kTagNull = 0, kTagNeeded = 1, kTagInit = 0xC, kTagFini = 0xD, kTagSoName = 0xE, kTagInitArray = 0x19, kTagFiniArray = 0x1A, kTagInitArrayBytes = 0x1B, kTagFiniArrayBytes = 0x1C,
    kTagFlags = 0x1E, kTagPreinitArray = 0x20, kTagPreinitArrayBytes = 0x21, kTagFingerprint = 0x61000007, kTagOriginalFileName = 0x61000009, kTagModuleInfo = 0x6100000D,
    kTagNeededModule = 0x6100000F, kTagModuleAttributes = 0x61000011, kTagExportLibrary = 0x61000013, kTagImportLibrary = 0x61000015, kTagExportLibraryAttributes = 0x61000017,
    kTagImportLibraryAttributes = 0x61000019, kTagHash = 0x61000025, kTagPltGot = 0x61000027, kTagJumpRelocations = 0x61000029, kTagPltRelocationType = 0x6100002B,
    kTagJumpRelocationBytes = 0x6100002D, kTagRelocations = 0x6100002F, kTagRelocationBytes = 0x61000031, kTagRelocationEntry = 0x61000033, kTagStrings = 0x61000035,
    kTagStringBytes = 0x61000037, kTagSymbols = 0x61000039, kTagSymbolEntry = 0x6100003B, kTagHashBytes = 0x6100003D, kTagSymbolBytes = 0x6100003F,
};
// The value of the module and library tags: name at bits 0-31 (offset in the strings), version at 32-47, id at 48-63.
constexpr uint32_t packed_name(uint64_t v) { return uint32_t(v); }
constexpr uint16_t packed_version(uint64_t v) { return uint16_t(v >> 32); }
constexpr uint16_t packed_id(uint64_t v) { return uint16_t(v >> 48); }

enum RelocationType : uint32_t {
    kRelocationNone = 0, kRelocation64 = 1, kRelocationPc32 = 2, kRelocationCopy = 5, kRelocationGlobalData = 6, kRelocationJumpSlot = 7, kRelocationRelative = 8, kRelocationTlsModule64 = 16,
    kRelocationTlsOffset64 = 17, kRelocationThreadOffset64 = 18, kRelocationTlsOffset32 = 21, kRelocationThreadOffset32 = 23,
};

struct SelfHeader {
    uint32_t magic; uint8_t version, mode, endian, attributes, category, program_type; uint16_t padding; uint16_t header_bytes, meta_bytes; uint32_t file_bytes, padding2;
    uint16_t segment_count, unknown; uint32_t padding3;
};
static_assert(sizeof(SelfHeader) == 0x20);
struct SelfSegment {
    uint64_t flags, offset, file_bytes, memory_bytes;
    bool encrypted() const { return flags >> 1 & 1; }
    bool compressed() const { return flags >> 3 & 1; }
    bool blocked() const { return flags >> 11 & 1; }                    // holds the data of program header number id()
    uint32_t id() const { return uint32_t(flags >> 20 & 0xFFF); }
};
static_assert(sizeof(SelfSegment) == 0x20);

inline constexpr uint32_t kProcessParamMagic = 0x4942524F, kModuleParamMagic = 0x3C13F4BF;      // "ORBI"
struct ProcessParam {
    uint64_t size; uint32_t magic, entry_count; uint64_t sdk_version, process_name, main_thread_name, main_thread_priority, main_thread_stack_size, libc_param, memory_param, file_param,
             preload_enable, unknown;                                    // the names and the rest are addresses
};
struct MemoryParam { uint64_t size, extended_page_table, flexible_memory_size, extended_memory_1, extended_gpu_page_table, extended_memory_2, extended_cpu_page_table; };
struct ModuleParam { uint64_t size; uint32_t magic, version, sdk_version, reserved; };

}  // namespace nue::legacy::ps4::loader
