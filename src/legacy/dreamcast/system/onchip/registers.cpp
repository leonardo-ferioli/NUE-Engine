// The table. Names, places and widths as Hitachi's manual has them; where the values at the start come from is in README.md.
#include "registers.hpp"

#include "nue/core.h"

#include <iterator>

namespace nue::legacy::dreamcast::system::onchip {

namespace {

constexpr uint32_t kAll = 0xFFFFFFFF;

constexpr Register kTable[] = {
    // CCN: address translation, caches, what happened
    {0xFF000000, 4, Use::kept, Part::none, 0xFFFFFCFF, 0, "PTEH"}, {0xFF000004, 4, Use::kept, Part::none, 0x1FFFFDFF, 0, "PTEL"}, {0xFF000008, 4, Use::kept, Part::none, kAll, 0, "TTB"},
    {0xFF00000C, 4, Use::kept, Part::none, kAll, 0, "TEA"}, {0xFF000010, 4, Use::action, Part::processor, 0xFCFCFF05, 0, "MMUCR"}, {0xFF000014, 1, Use::idle, Part::none, 0xFF, 0, "BASRA"},
    {0xFF000018, 1, Use::idle, Part::none, 0xFF, 0, "BASRB"}, {0xFF00001C, 4, Use::action, Part::processor, 0x89AF, 0, "CCR"}, {0xFF000020, 4, Use::kept, Part::none, 0x3FC, 0, "TRA"},
    {0xFF000024, 4, Use::kept, Part::none, 0xFFF, 0, "EXPEVT"}, {0xFF000028, 4, Use::kept, Part::none, 0xFFF, 0, "INTEVT"}, {0xFF000030, 4, Use::shown, Part::none, 0, 0x040205C1, "PVR"},
    {0xFF000034, 4, Use::kept, Part::none, 0xF, 0, "PTEA"}, {0xFF000038, 4, Use::action, Part::processor, 0x1C, 0x10, "QACR0"}, {0xFF00003C, 4, Use::action, Part::processor, 0x1C, 0x10, "QACR1"},
    {0xFF000044, 4, Use::shown, Part::none, 0, 0, "PRR"},
    // counters for measuring
    {0xFF000084, 2, Use::action, Part::performance, 0xE13F, 0, "PMCR1"}, {0xFF000088, 2, Use::action, Part::performance, 0xE13F, 0, "PMCR2"},
    {0xFF100004, 4, Use::action, Part::performance, 0, 0, "PMCTR1H"}, {0xFF100008, 4, Use::action, Part::performance, 0, 0, "PMCTR1L"},
    {0xFF10000C, 4, Use::action, Part::performance, 0, 0, "PMCTR2H"}, {0xFF100010, 4, Use::action, Part::performance, 0, 0, "PMCTR2L"},
    // UBC: breakpoints
    {0xFF200000, 4, Use::idle, Part::none, kAll, 0, "BARA"}, {0xFF200004, 1, Use::idle, Part::none, 0x0F, 0, "BAMRA"}, {0xFF200008, 2, Use::idle, Part::none, 0x7F, 0, "BBRA"},
    {0xFF20000C, 4, Use::idle, Part::none, kAll, 0, "BARB"}, {0xFF200010, 1, Use::idle, Part::none, 0x0F, 0, "BAMRB"}, {0xFF200014, 2, Use::idle, Part::none, 0x7F, 0, "BBRB"},
    {0xFF200018, 4, Use::idle, Part::none, kAll, 0, "BDRB"}, {0xFF20001C, 4, Use::idle, Part::none, kAll, 0, "BDMRB"}, {0xFF200020, 2, Use::idle, Part::none, 0xC4C9, 0, "BRCR"},
    // BSC: how memory is connected, refreshing it, pins
    {0xFF800000, 4, Use::idle, Part::none, 0x033EFFFD, 0, "BCR1"}, {0xFF800004, 2, Use::idle, Part::none, 0x3FFD, 0x3FFC, "BCR2"}, {0xFF800008, 4, Use::idle, Part::none, 0x77777777, 0x77777777, "WCR1"},
    {0xFF80000C, 4, Use::idle, Part::none, 0xFFFEEFFF, 0xFFFEEFFF, "WCR2"}, {0xFF800010, 4, Use::idle, Part::none, 0x07777777, 0x07777777, "WCR3"}, {0xFF800014, 4, Use::idle, Part::none, 0xF8BBFFFF, 0xC0091224, "MCR"},
    {0xFF800018, 2, Use::idle, Part::none, 0xFFFF, 0, "PCR"}, {0xFF80001C, 2, Use::action, Part::refresh, 0xFFFF, 0x10, "RTCSR"}, {0xFF800020, 2, Use::action, Part::refresh, 0xFFFF, 0, "RTCNT"},
    {0xFF800024, 2, Use::action, Part::refresh, 0xFFFF, 0x5E, "RTCOR"}, {0xFF800028, 2, Use::action, Part::refresh, 0xFFFF, 0, "RFCR"}, {0xFF80002C, 4, Use::kept, Part::none, kAll, 0x000A03F0, "PCTRA"},
    {0xFF800030, 2, Use::action, Part::pins, 0xFFFF, 0, "PDTRA"}, {0xFF800040, 4, Use::idle, Part::none, 0xFF, 0, "PCTRB"}, {0xFF800044, 2, Use::idle, Part::none, 0xF, 0, "PDTRB"},
    {0xFF800048, 2, Use::idle, Part::none, 0xFFFF, 0, "GPIOIC"},
    // DMAC
    {0xFFA00000, 4, Use::action, Part::dma, kAll, 0, "SAR0"}, {0xFFA00004, 4, Use::action, Part::dma, kAll, 0, "DAR0"}, {0xFFA00008, 4, Use::action, Part::dma, 0x00FFFFFF, 0, "DMATCR0"}, {0xFFA0000C, 4, Use::action, Part::dma, 0xFF0FFFF7, 0, "CHCR0"},
    {0xFFA00010, 4, Use::action, Part::dma, kAll, 0, "SAR1"}, {0xFFA00014, 4, Use::action, Part::dma, kAll, 0, "DAR1"}, {0xFFA00018, 4, Use::action, Part::dma, 0x00FFFFFF, 0, "DMATCR1"}, {0xFFA0001C, 4, Use::action, Part::dma, 0xFF0FFFF7, 0, "CHCR1"},
    {0xFFA00020, 4, Use::action, Part::dma, kAll, 0, "SAR2"}, {0xFFA00024, 4, Use::action, Part::dma, kAll, 0, "DAR2"}, {0xFFA00028, 4, Use::action, Part::dma, 0x00FFFFFF, 0, "DMATCR2"}, {0xFFA0002C, 4, Use::action, Part::dma, 0xFF0AFFF7, 0x1201, "CHCR2"},
    {0xFFA00030, 4, Use::action, Part::dma, kAll, 0, "SAR3"}, {0xFFA00034, 4, Use::action, Part::dma, kAll, 0, "DAR3"}, {0xFFA00038, 4, Use::action, Part::dma, 0x00FFFFFF, 0, "DMATCR3"}, {0xFFA0003C, 4, Use::action, Part::dma, 0xFF0AFFF7, 0, "CHCR3"},
    {0xFFA00040, 4, Use::action, Part::dma, 0x8307, 0x8201, "DMAOR"},
    // CPG: clocks, sleeping; the watchdog, whose registers are written with a word that says it is no accident
    {0xFFC00000, 2, Use::action, Part::clocks, 0x0FFF, 0x0E0A, "FRQCR"}, {0xFFC00004, 1, Use::action, Part::clocks, 0xFF, 0, "STBCR"}, {0xFFC00008, 2, Use::action, Part::watchdog, 0xFFFF, 0, "WTCNT"},
    {0xFFC0000C, 2, Use::action, Part::watchdog, 0xFFFF, 0, "WTCSR"}, {0xFFC00010, 1, Use::idle, Part::none, 0x83, 0, "STBCR2"},
    // RTC: it has no crystal on this console, and stands
    {0xFFC80000, 1, Use::shown, Part::none, 0, 0, "R64CNT"}, {0xFFC80004, 1, Use::idle, Part::none, 0x7F, 0, "RSECCNT"}, {0xFFC80008, 1, Use::idle, Part::none, 0x7F, 0, "RMINCNT"}, {0xFFC8000C, 1, Use::idle, Part::none, 0x3F, 0, "RHRCNT"},
    {0xFFC80010, 1, Use::idle, Part::none, 0x07, 0, "RWKCNT"}, {0xFFC80014, 1, Use::idle, Part::none, 0x3F, 0, "RDAYCNT"}, {0xFFC80018, 1, Use::idle, Part::none, 0x1F, 0, "RMONCNT"}, {0xFFC8001C, 2, Use::idle, Part::none, 0xFFFF, 0, "RYRCNT"},
    {0xFFC80020, 1, Use::idle, Part::none, 0xFF, 0, "RSECAR"}, {0xFFC80024, 1, Use::idle, Part::none, 0xFF, 0, "RMINAR"}, {0xFFC80028, 1, Use::idle, Part::none, 0xBF, 0, "RHRAR"}, {0xFFC8002C, 1, Use::idle, Part::none, 0x87, 0, "RWKAR"},
    {0xFFC80030, 1, Use::idle, Part::none, 0xBF, 0, "RDAYAR"}, {0xFFC80034, 1, Use::idle, Part::none, 0x9F, 0, "RMONAR"}, {0xFFC80038, 1, Use::idle, Part::none, 0x99, 0, "RCR1"}, {0xFFC8003C, 1, Use::idle, Part::none, 0xFF, 0x09, "RCR2"},
    // INTC
    {0xFFD00000, 2, Use::action, Part::interrupts, 0x4380, 0, "ICR"}, {0xFFD00004, 2, Use::action, Part::interrupts, 0xFFFF, 0, "IPRA"}, {0xFFD00008, 2, Use::action, Part::interrupts, 0xFFF0, 0, "IPRB"},
    {0xFFD0000C, 2, Use::action, Part::interrupts, 0xFFFF, 0, "IPRC"}, {0xFFD00010, 2, Use::shown, Part::none, 0, 0, "IPRD"},
    // TMU
    {0xFFD80000, 1, Use::idle, Part::none, 1, 0, "TOCR"}, {0xFFD80004, 1, Use::action, Part::timers, 7, 0, "TSTR"},
    {0xFFD80008, 4, Use::action, Part::timers, kAll, kAll, "TCOR0"}, {0xFFD8000C, 4, Use::action, Part::timers, kAll, kAll, "TCNT0"}, {0xFFD80010, 2, Use::action, Part::timers, 0x013F, 0, "TCR0"},
    {0xFFD80014, 4, Use::action, Part::timers, kAll, kAll, "TCOR1"}, {0xFFD80018, 4, Use::action, Part::timers, kAll, kAll, "TCNT1"}, {0xFFD8001C, 2, Use::action, Part::timers, 0x013F, 0, "TCR1"},
    {0xFFD80020, 4, Use::action, Part::timers, kAll, kAll, "TCOR2"}, {0xFFD80024, 4, Use::action, Part::timers, kAll, kAll, "TCNT2"}, {0xFFD80028, 2, Use::action, Part::timers, 0x03FF, 0, "TCR2"},
    {0xFFD8002C, 4, Use::shown, Part::none, 0, 0, "TCPR2"},
    // SCI, the port without queues: always ready, and nothing comes
    {0xFFE00000, 1, Use::idle, Part::none, 0xFF, 0, "SCSMR1"}, {0xFFE00004, 1, Use::idle, Part::none, 0xFF, 0xFF, "SCBRR1"}, {0xFFE00008, 1, Use::idle, Part::none, 0xFF, 0, "SCSCR1"}, {0xFFE0000C, 1, Use::idle, Part::none, 0xFF, 0xFF, "SCTDR1"},
    {0xFFE00010, 1, Use::idle, Part::none, 0x01, 0x84, "SCSSR1"}, {0xFFE00014, 1, Use::shown, Part::none, 0, 0, "SCRDR1"}, {0xFFE00018, 1, Use::idle, Part::none, 0x0D, 0, "SCSCMR1"}, {0xFFE0001C, 1, Use::idle, Part::none, 0x8F, 0, "SCSPTR1"},
    // SCIF
    {0xFFE80000, 2, Use::kept, Part::none, 0x7B, 0, "SCSMR2"}, {0xFFE80004, 1, Use::kept, Part::none, 0xFF, 0xFF, "SCBRR2"}, {0xFFE80008, 2, Use::action, Part::serial, 0xFA, 0, "SCSCR2"}, {0xFFE8000C, 1, Use::action, Part::serial, 0xFF, 0, "SCFTDR2"},
    {0xFFE80010, 2, Use::action, Part::serial, 0xF3, 0x60, "SCFSR2"}, {0xFFE80014, 1, Use::action, Part::serial, 0, 0, "SCFRDR2"}, {0xFFE80018, 2, Use::action, Part::serial, 0xFF, 0, "SCFCR2"}, {0xFFE8001C, 2, Use::action, Part::serial, 0, 0, "SCFDR2"},
    {0xFFE80020, 2, Use::action, Part::serial, 0xF3, 0, "SCSPTR2"}, {0xFFE80024, 2, Use::action, Part::serial, 1, 0, "SCLSR2"},
    // UDI: for a debugger
    {0xFFF00000, 2, Use::shown, Part::none, 0, 0xFFFF, "SDIR"}, {0xFFF00008, 4, Use::idle, Part::none, kAll, 0, "SDDR"},
};
static_assert(std::size(kTable) < 255, "a place in the table fits in a byte");

// Writing anywhere in these sets a mode of the memory chips; the address is the value. Nothing can be read there.
constexpr bool memory_mode(uint32_t address) { return address >= 0xFF900000 && address < 0xFF980000; }

}  // namespace

Registers::Registers(uint32_t report_limit) : report_limit_(report_limit) {
    for (size_t i = 0; i < std::size(kTable); ++i) which_[index(kTable[i].address)] = uint8_t(i + 1);
    reset();
}

void Registers::reset() {
    values_.fill(0);
    for (const Register& r : kTable) values_[index(r.address)] = r.start;
}

const Register* Registers::find(uint32_t address) const {
    const uint8_t place = which_[index(address)];
    const Register* r = place ? &kTable[place - 1] : nullptr;
    return r && r->address == address ? r : nullptr;
}

void Registers::nobody(uint32_t address, bool write, uint32_t value, unsigned bytes) {
    if (write && memory_mode(address)) return;
    if (told_nobody_.size() >= report_limit_ || !told_nobody_.insert(uint64_t(write) << 32 | address).second) return;
    const char* more = told_nobody_.size() == report_limit_ ? ". There are too many of these: the next ones are not written down" : "";
    if (write) nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "the program writes %08X (%u bytes) to %08X on the processor's chip: no register that is known%s", unsigned(value), bytes, unsigned(address), more);
    else nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "the program reads %08X (%u bytes) on the processor's chip: no register that is known. It gets 0%s", unsigned(address), bytes, more);
}

void Registers::only_shown(uint32_t address, uint32_t value) {
    const Register* r = find(address);
    if (!r || told_write_[index(address)]) return;
    told_write_.set(index(address));
    nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "the program writes %08X to %s, which can only be read", unsigned(value), r->name);
}

void Registers::idle(const Register& r, uint32_t value) {
    if (told_write_[index(r.address)]) return;
    told_write_.set(index(r.address));
    nue_log_write(NUE_LOG_INFO, "dreamcast.system", nullptr, 0, "%s is %08X: kept, and nothing here depends on it", r.name, unsigned(value));
}

void Registers::refused(uint32_t address, unsigned reason, const char* why) {
    uint8_t& told = told_reasons_[index(address)];
    if (told >> reason & 1u) return;
    told = uint8_t(told | 1u << reason);
    const Register* r = find(address);
    nue_log_write(NUE_LOG_WARN, "dreamcast.system", nullptr, 0, "%s: %s", r ? r->name : "the processor's chip", why);
}

}  // namespace nue::legacy::dreamcast::system::onchip
