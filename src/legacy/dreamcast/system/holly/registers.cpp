// The table. Names as KallistiOS and the hardware's documents have them; bits and values at the start as several emulators and libraries agree on them (README.md, "Origin").
#include "registers.hpp"

#include "nue/core.h"

#include <iterator>

namespace nue::legacy::dreamcast::system::holly {

namespace {

constexpr uint32_t kNormal = 0x003FFFFF, kExternal = 0xF, kErrors = 0x9FFFFFFF;                      // the events that there are
constexpr uint32_t kBlock = 0x1FFFFFE0;                                                             // an address in steps of 32 bytes

constexpr Register kTable[] = {
    // channel 2, sorted lists
    {0x6800, Use::kept, 0x03FFFFE0, 0x10000000, "SB_C2DSTAT"}, {0x6804, Use::kept, 0x00FFFFE0, 0, "SB_C2DLEN"}, {0x6808, Use::action, 1, 0, "SB_C2DST"},
    {0x6810, Use::kept, 0x07FFFFE0, 0x08000000, "SB_SDSTAW"}, {0x6814, Use::kept, 0x07FFFFE0, 0x08000000, "SB_SDBAAW"}, {0x6818, Use::kept, 1, 0, "SB_SDWLT"}, {0x681C, Use::kept, 1, 0, "SB_SDLAS"},
    {0x6820, Use::action, 1, 0, "SB_SDST"}, {0x6860, Use::shown, 0, 0, "SB_SDDIV"},
    // the bus itself
    {0x6840, Use::idle, 0x01, 0, "SB_DBREQM"}, {0x6844, Use::idle, 0x1F, 0, "SB_BAVLWC"}, {0x6848, Use::idle, 0x0F, 0, "SB_C2DPRYC"}, {0x684C, Use::idle, 0x03, 0, "SB_C2DMAXL"},
    {0x6880, Use::shown, 0, 8, "SB_TFREM"}, {0x6884, Use::kept, 1, 0, "SB_LMMODE0"}, {0x6888, Use::kept, 1, 0, "SB_LMMODE1"}, {0x688C, Use::shown, 0, 0, "SB_FFST"}, {0x6890, Use::action, 0, 0, "SB_SFRES"},
    {0x689C, Use::shown, 0, 0, "SB_SBREV"}, {0x68A0, Use::idle, 0x80000000, 0, "SB_RBSPLT"}, {0x68A4, Use::idle, 0, 0, "68A4"}, {0x68AC, Use::idle, 0, 0, "68AC"},
    // interrupts
    {0x6900, Use::action, kNormal, 0, "SB_ISTNRM"}, {0x6904, Use::action, kExternal, 0, "SB_ISTEXT"}, {0x6908, Use::action, kErrors, 0, "SB_ISTERR"},
    {0x6910, Use::kept, kNormal, 0, "SB_IML2NRM"}, {0x6914, Use::kept, kExternal, 0, "SB_IML2EXT"}, {0x6918, Use::kept, kErrors, 0, "SB_IML2ERR"},
    {0x6920, Use::kept, kNormal, 0, "SB_IML4NRM"}, {0x6924, Use::kept, kExternal, 0, "SB_IML4EXT"}, {0x6928, Use::kept, kErrors, 0, "SB_IML4ERR"},
    {0x6930, Use::kept, kNormal, 0, "SB_IML6NRM"}, {0x6934, Use::kept, kExternal, 0, "SB_IML6EXT"}, {0x6938, Use::kept, kErrors, 0, "SB_IML6ERR"},
    {0x6940, Use::kept, kNormal, 0, "SB_PDTNRM"}, {0x6944, Use::kept, kExternal, 0, "SB_PDTEXT"}, {0x6950, Use::kept, kNormal, 0, "SB_G2DTNRM"}, {0x6954, Use::kept, kExternal, 0, "SB_G2DTEXT"},
    // Maple
    {0x6C04, Use::kept, kBlock, 0, "SB_MDSTAR"}, {0x6C10, Use::kept, 1, 0, "SB_MDTSEL"}, {0x6C14, Use::action, 1, 0, "SB_MDEN"}, {0x6C18, Use::action, 1, 0, "SB_MDST"},
    {0x6C80, Use::kept, 0xFFFF130F, 0x3A980000, "SB_MSYS"}, {0x6C84, Use::shown, 0, 0xFF, "SB_MST"}, {0x6C88, Use::action, 1, 0, "SB_MSHTCL"}, {0x6C8C, Use::hidden, 0x7F7F, 0x7F00, "SB_MDAPRO"},
    {0x6CE8, Use::kept, 1, 1, "SB_MMSEL"}, {0x6CF4, Use::shown, 0, 0, "SB_MTXDAD"}, {0x6CF8, Use::shown, 0, 0, "SB_MRXDAD"}, {0x6CFC, Use::shown, 0, 0, "SB_MRXDBD"},
    // the disc
    {0x7404, Use::kept, kBlock, 0, "SB_GDSTAR"}, {0x7408, Use::kept, 0x01FFFFFF, 0, "SB_GDLEN"}, {0x740C, Use::kept, 1, 0, "SB_GDDIR"}, {0x7414, Use::action, 1, 0, "SB_GDEN"}, {0x7418, Use::action, 1, 0, "SB_GDST"},
    {0x7480, Use::idle, 0x1FFF, 0, "SB_G1RRC"}, {0x7484, Use::idle, 0x1FFF, 0, "SB_G1RWC"}, {0x7488, Use::idle, 0x1FFF, 0, "SB_G1FRC"}, {0x748C, Use::idle, 0x1FFF, 0, "SB_G1FWC"},
    {0x7490, Use::idle, 0xFFFF, 0, "SB_G1CRC"}, {0x7494, Use::idle, 0xFFFF, 0, "SB_G1CWC"}, {0x74A0, Use::idle, 0xFFFF, 0, "SB_G1GDRC"}, {0x74A4, Use::idle, 0xFFFF, 0, "SB_G1GDWC"},
    {0x74B0, Use::shown, 0, 0, "SB_G1SYSM"}, {0x74B4, Use::idle, 1, 0, "SB_G1CRDYC"}, {0x74B8, Use::hidden, 0x7F7F, 0x7F00, "SB_GDAPRO"}, {0x74E4, Use::idle, 0x001FFFFF, 0, "74E4"},
    {0x74F4, Use::shown, 0, 0, "SB_GDSTARD"}, {0x74F8, Use::shown, 0, 0, "SB_GDLEND"},
    // G2: sound, two for the expansion port, one for development
    {0x7800, Use::kept, kBlock, 0, "SB_ADSTAG"}, {0x7804, Use::kept, kBlock, 0, "SB_ADSTAR"}, {0x7808, Use::kept, 0x81FFFFE0, 0, "SB_ADLEN"}, {0x780C, Use::kept, 1, 0, "SB_ADDIR"},
    {0x7810, Use::action, 7, 0, "SB_ADTSEL"}, {0x7814, Use::action, 1, 0, "SB_ADEN"}, {0x7818, Use::action, 1, 0, "SB_ADST"}, {0x781C, Use::action, 1, 0, "SB_ADSUSP"},
    {0x7820, Use::kept, kBlock, 0, "SB_E1STAG"}, {0x7824, Use::kept, kBlock, 0, "SB_E1STAR"}, {0x7828, Use::kept, 0x81FFFFE0, 0, "SB_E1LEN"}, {0x782C, Use::kept, 1, 0, "SB_E1DIR"},
    {0x7830, Use::action, 7, 0, "SB_E1TSEL"}, {0x7834, Use::action, 1, 0, "SB_E1EN"}, {0x7838, Use::action, 1, 0, "SB_E1ST"}, {0x783C, Use::action, 1, 0, "SB_E1SUSP"},
    {0x7840, Use::kept, kBlock, 0, "SB_E2STAG"}, {0x7844, Use::kept, kBlock, 0, "SB_E2STAR"}, {0x7848, Use::kept, 0x81FFFFE0, 0, "SB_E2LEN"}, {0x784C, Use::kept, 1, 0, "SB_E2DIR"},
    {0x7850, Use::action, 7, 0, "SB_E2TSEL"}, {0x7854, Use::action, 1, 0, "SB_E2EN"}, {0x7858, Use::action, 1, 0, "SB_E2ST"}, {0x785C, Use::action, 1, 0, "SB_E2SUSP"},
    {0x7860, Use::kept, kBlock, 0, "SB_DDSTAG"}, {0x7864, Use::kept, kBlock, 0, "SB_DDSTAR"}, {0x7868, Use::kept, 0x81FFFFE0, 0, "SB_DDLEN"}, {0x786C, Use::kept, 1, 0, "SB_DDDIR"},
    {0x7870, Use::action, 7, 0, "SB_DDTSEL"}, {0x7874, Use::action, 1, 0, "SB_DDEN"}, {0x7878, Use::action, 1, 0, "SB_DDST"}, {0x787C, Use::action, 1, 0, "SB_DDSUSP"},
    {0x7880, Use::shown, 0, 0x12, "SB_G2ID"}, {0x7890, Use::idle, 0x3FF, 0x3FF, "SB_G2DSTO"}, {0x7894, Use::idle, 0x3FF, 0x3FF, "SB_G2TRTO"}, {0x7898, Use::idle, 0xFF, 0, "SB_G2MDMTO"}, {0x789C, Use::idle, 0xFF, 0, "SB_G2MDMW"},
    {0x78A0, Use::idle, 0, 0, "78A0"}, {0x78A4, Use::idle, 0, 0, "78A4"}, {0x78A8, Use::idle, 0, 0, "78A8"}, {0x78AC, Use::idle, 0, 0, "78AC"}, {0x78B0, Use::idle, 0, 0, "78B0"}, {0x78B4, Use::idle, 0, 0, "78B4"},
    {0x78B8, Use::idle, 0, 0, "78B8"}, {0x78BC, Use::hidden, 0x7F7F, 0x7F00, "SB_G2APRO"},
    {0x78C0, Use::shown, 0, 0, "SB_ADSTAGD"}, {0x78C4, Use::shown, 0, 0, "SB_ADSTARD"}, {0x78C8, Use::shown, 0, 0, "SB_ADLEND"}, {0x78D0, Use::shown, 0, 0, "SB_E1STAGD"}, {0x78D4, Use::shown, 0, 0, "SB_E1STARD"},
    {0x78D8, Use::shown, 0, 0, "SB_E1LEND"}, {0x78E0, Use::shown, 0, 0, "SB_E2STAGD"}, {0x78E4, Use::shown, 0, 0, "SB_E2STARD"}, {0x78E8, Use::shown, 0, 0, "SB_E2LEND"}, {0x78F0, Use::shown, 0, 0, "SB_DDSTAGD"},
    {0x78F4, Use::shown, 0, 0, "SB_DDSTARD"}, {0x78F8, Use::shown, 0, 0, "SB_DDLEND"},
    // the PowerVR2
    {0x7C00, Use::kept, kBlock, 0, "SB_PDSTAP"}, {0x7C04, Use::kept, kBlock, 0, "SB_PDSTAR"}, {0x7C08, Use::kept, 0x00FFFFE0, 0, "SB_PDLEN"}, {0x7C0C, Use::kept, 1, 0, "SB_PDDIR"}, {0x7C10, Use::kept, 1, 0, "SB_PDTSEL"},
    {0x7C14, Use::action, 1, 0, "SB_PDEN"}, {0x7C18, Use::action, 1, 0, "SB_PDST"}, {0x7C80, Use::hidden, 0x7F7F, 0x7F00, "SB_PDAPRO"},
    {0x7CF0, Use::shown, 0, 0, "SB_PDSTAPD"}, {0x7CF4, Use::shown, 0, 0, "SB_PDSTARD"}, {0x7CF8, Use::shown, 0, 0, "SB_PDLEND"},
};
static_assert(std::size(kTable) < 255, "a place in the table fits in a byte");

// The four windows are written with a word in the high half that says that it is no accident.
constexpr struct { uint16_t address, word; } kKeys[] = {{kMdApro, 0x6155}, {kGdApro, 0x8843}, {kG2Apro, 0x4659}, {kPdApro, 0x6702}};

const char* what_is_there(uint32_t address) { return address >= 0x7000 && address < 0x7100 ? "the disc drive, which is not here" : "no register that is known"; }

}  // namespace

Registers::Registers() {
    for (size_t i = 0; i < std::size(kTable); ++i) which_[index(kTable[i].address)] = uint8_t(i + 1);
    reset();
}

void Registers::reset() {
    values_.fill(0);
    for (const Register& r : kTable) values_[index(r.address)] = r.start;
}

const Register* Registers::find(uint32_t address) const {
    const uint8_t place = which_[index(address)];
    return place ? &kTable[place - 1] : nullptr;
}

uint32_t Registers::read(uint32_t address) {
    const Register* r = find(address);
    if (r) return r->use == Use::hidden ? 0 : values_[index(address)];
    if (!told_read_[index(address)]) {
        told_read_.set(index(address));
        nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "the program reads 005F%04X of the system bus: %s. It gets 0", unsigned(address & ~3u), what_is_there(address));
    }
    return 0;
}

void Registers::write(uint32_t address, uint32_t value) {
    const Register* r = find(address);
    const bool first = !told_write_[index(address)];
    if (!r) {
        told_write_.set(index(address));
        if (first) nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "the program writes %08X to 005F%04X of the system bus: %s", unsigned(value), unsigned(address & ~3u), what_is_there(address));
        return;
    }
    if (r->use == Use::shown) {
        told_write_.set(index(address));
        if (first) nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "the program writes %08X to %s, which can only be read", unsigned(value), r->name);
        return;
    }
    for (const auto& key : kKeys) if (key.address == r->address && value >> 16 != key.word) return refused(address, 0, "without the word that opens it");
    if (r->use == Use::idle && first) {
        told_write_.set(index(address));
        nue_log_write(NUE_LOG_INFO, "dreamcast.system", nullptr, 0, "%s is %08X: kept, and nothing here depends on it", r->name, unsigned(value));
    }
    values_[index(address)] = (value & r->bits) | (r->start & ~r->bits);
}

void Registers::refused(uint32_t address, unsigned reason, const char* why) {
    uint8_t& told = told_reasons_[index(address)];
    if (told >> reason & 1u) return;
    told = uint8_t(told | 1u << reason);
    const Register* r = find(address);
    nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "%s: %s. Nothing happens", r ? r->name : "the system bus", why);
}

}  // namespace nue::legacy::dreamcast::system::holly
