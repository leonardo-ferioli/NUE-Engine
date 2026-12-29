// The registers of the system bus: where they are, which bits they keep, and what they hold when the console is switched on. What a register does is in the file of the part it belongs to.
#pragma once

#include <array>
#include <bitset>
#include <cstdint>

namespace nue::legacy::dreamcast::system::holly {

inline constexpr uint32_t kFirst = 0x6800, kEnd = 0x7D00;                                   // the low halves of 0x005F6800 and of the address behind the last register

// Registers are named by the low half of their address and by the name that documents give them without its "SB_".
enum Address : uint32_t {
    kC2dStat = 0x6800, kC2dLen = 0x6804, kC2dSt = 0x6808, kSdStaw = 0x6810, kSdBaaw = 0x6814, kSdWlt = 0x6818, kSdLas = 0x681C, kSdSt = 0x6820, kSdDiv = 0x6860,
    kLmMode0 = 0x6884, kLmMode1 = 0x6888, kFfSt = 0x688C, kSfRes = 0x6890, kSbRev = 0x689C,
    kIstNrm = 0x6900, kIstExt = 0x6904, kIstErr = 0x6908,
    kIml2Nrm = 0x6910, kIml4Nrm = 0x6920, kIml6Nrm = 0x6930, kIml6Err = 0x6938,             // each is followed by the one for ISTEXT and the one for ISTERR
    kPdtNrm = 0x6940, kPdtExt = 0x6944, kG2dtNrm = 0x6950, kG2dtExt = 0x6954,
    kMdStar = 0x6C04, kMdtSel = 0x6C10, kMdEn = 0x6C14, kMdSt = 0x6C18, kMsys = 0x6C80, kMst = 0x6C84, kMshtcl = 0x6C88, kMdApro = 0x6C8C, kMmSel = 0x6CE8, kMtxDad = 0x6CF4, kMrxDad = 0x6CF8, kMrxDbd = 0x6CFC,
    kGdStar = 0x7404, kGdLen = 0x7408, kGdDir = 0x740C, kGdEn = 0x7414, kGdSt = 0x7418, kG1Sysm = 0x74B0, kGdApro = 0x74B8, kGdStard = 0x74F4, kGdLend = 0x74F8,
    // the first of the four channels of G2, the one for sound; the others follow in steps of kG2Step, their counters in steps of kG2CounterStep
    kAdStag = 0x7800, kAdStar = 0x7804, kAdLen = 0x7808, kAdDir = 0x780C, kAdtSel = 0x7810, kAdEn = 0x7814, kAdSt = 0x7818, kAdSusp = 0x781C, kG2Step = 0x20,
    kAdStagd = 0x78C0, kAdStard = 0x78C4, kAdLend = 0x78C8, kG2CounterStep = 0x10,
    kG2Id = 0x7880, kG2Apro = 0x78BC,
    kPdStap = 0x7C00, kPdStar = 0x7C04, kPdLen = 0x7C08, kPdDir = 0x7C0C, kPdtSel = 0x7C10, kPdEn = 0x7C14, kPdSt = 0x7C18, kPdApro = 0x7C80, kPdStapd = 0x7CF0, kPdStard = 0x7CF4, kPdLend = 0x7CF8,
};

enum class Use : uint8_t {
    kept,                                                          // what the program writes, for the part that needs it
    action,                                                        // a write does something: its part takes it
    shown,                                                         // only to be read
    hidden,                                                        // only to be written: reads as 0
    idle,                                                          // kept, and nothing here depends on it
};

struct Register {
    uint16_t address;
    Use use;
    uint32_t bits;                                                 // the ones that a program can change. The others stay as they are at the start
    uint32_t start;
    const char* name;
};

class Registers {
public:
    Registers();
    void reset();                                                  // as when the console is switched on

    // For the parts: the value itself. `address` is one of the names above.
    uint32_t& operator[](uint32_t address) { return values_[index(address)]; }
    uint32_t operator[](uint32_t address) const { return values_[index(address)]; }

    // For the program: any address from kFirst up to kEnd. The log hears once of each register that is not known, that cannot be written, or that has no effect.
    uint32_t read(uint32_t address);
    void write(uint32_t address, uint32_t value);
    const Register* find(uint32_t address) const;                  // null: there is none

    // Something the program did there that a part does not follow, with the name of the register: once for each `reason` (0 to 7).
    void refused(uint32_t address, unsigned reason, const char* why);

private:
    static constexpr uint32_t kCount = (kEnd - kFirst) / 4;
    static constexpr uint32_t index(uint32_t address) { return (address - kFirst) / 4; }

    std::array<uint32_t, kCount> values_{};
    std::array<uint8_t, kCount> which_{};                          // its place in the table + 1
    std::bitset<kCount> told_read_, told_write_;
    std::array<uint8_t, kCount> told_reasons_{};
};

}  // namespace nue::legacy::dreamcast::system::holly
