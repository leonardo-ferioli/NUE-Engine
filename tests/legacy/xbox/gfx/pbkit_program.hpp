// How a program written without the SDK brings the chip up: nxdk's pb_init in its order, one function per part, so that a test can look at the chip between them. Origin and
// licence as in pbkit_interrupts.hpp. Left out: what does not touch the chip (memory, events, the processor's clock), and the zeros it stores where it has just stored zeros.
#pragma once
#include "pbkit_interrupts.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace xbox_test {

class PbkitProgram : public PbkitInterrupts {
public:
    // The memory it would have been given, from the end of a retail console's RAM down.
    static constexpr uint32_t kLimit = 0x03FFAFFF, kPushbuffer = 0x03F00000, kNotes8 = 0x03FFA000, kNotes2 = 0x03FF9000, kNotes7 = 0x03FF8000, kPictures = 0x03B00000, kDepth = 0x039D4000;
    static constexpr uint32_t kWidth = 640, kHeight = 480, kPitch = 2560, kBufferBytes = kPitch * kHeight;

    // word_by_word: the chip is told of every word by itself, and may take each away before the next one is there.
    PbkitProgram(TestMachine& machine, nue::legacy::xbox::gfx::Nv2a& chip, bool word_by_word) : PbkitInterrupts(machine, chip), word_by_word_(word_by_word) {
        for (uint32_t n = 0; n < 3; ++n) buffers[n] = kPictures + n * kBufferBytes;
    }

    uint32_t back = 1;                                              // the picture that is being drawn
    uint32_t object(uint32_t handle) const { return instances_[handle]; }                   // in units of 16 bytes
    uint32_t context() const { return context_; }
    uint32_t instance(uint32_t at, uint32_t offset) { return r(0x700000 + (at << 4) + offset); }
    uint64_t ticks() { return uint64_t(r(0x9410)) << 27 | r(0x9400) >> 5; }
    uint8_t crtc(uint8_t index) { w8(0x6013D4, index); return r8(0x6013D5); }

    void switch_on() {
        w8(0x6813C8, 0);                                            // the palette as a straight line: no gamma
        for (int n = 0; n < 256; ++n) for (int c = 0; c < 3; ++c) w8(0x6813C9, uint8_t(n));
        w(0x1804, r(0x1804) | 4);
        w(0x600140, 0);
        w(0x9140, 0);
        for (uint32_t at : {0x200u, 0x140u, 0x100200u, 0x100204u}) r(at);                   // kept for when the program ends
        w(0x1830, 0);
        w(0x180C, 0xF800);
        w(0x200, ~0u);
        w(0x140, 1);
        // PTIMER at 31.25 MHz, from the word of the core's PLL
        const uint32_t pll = r(0x680500), m = pll & 0xFF, n = pll >> 8 & 0xFF, p = pll >> 16 & 7;
        if (!m) { ++errors; return; }
        const uint32_t clock = 16666666 * n / (1u << p) / m, wanted = 31250000, scale = (std::max(clock, wanted) + 0xFFFF) / 0x10000;
        w(0x9200, (clock + scale - 1) / scale - 1);
        w(0x9210, (wanted + scale - 1) / scale - 1);
        w(0x9420, ~0u);
        if ((r(0x100200) & 3) != 3) ++errors;
    }

    // The table of handles at 0x10000, the records of the channels at 0x11000, objects and contexts behind them.
    void instance_memory() {
        w(0x2210, 0x03000100);
        w(0x2214, 0x11200 << 7 | 0x110);
        free_ = 0x110A;
        w(0x100214, r(0x100214) & ~1u);
        for (uint32_t n = 0; n < 0x5000; n += 4) w(0x710000 + n, 0);
        table_ = take(8);
    }

    void display() {
        w8(0x6013D4, 31); const uint8_t lock = r8(0x6013D5);        // two extended registers that have to be opened
        w8(0x6013D4, 31); w8(0x6013D5, 87);
        w8(0x6013D4, 82); const uint8_t arbiter = r8(0x6013D5);
        w8(0x6013D4, 82); w8(0x6013D5, uint8_t(arbiter + 4));
        for (uint32_t at : {0x8088u, 0x808Cu}) {
            const uint32_t clear = at == 0x8088 ? 0xFFFFF43F : 0xFFFFF40F, set = 0x400;     // how the overlay takes its turns at memory
            w(at, (r(at) & clear) | set);
            w(at, (r(at) & (clear << 16 | clear >> 16)) | set << 16);
        }
        w8(0x6013D4, 32); w8(0x6013D5, 41);
        w8(0x6013D4, 27); w8(0x6013D5, 5);
        if (!lock) { w8(0x6013D4, 31); w8(0x6013D5, 153); }
        w(0x600804, (r(0x600804) & ~7u) | 2);
        const std::pair<uint32_t, uint32_t> overlay[] = {{0x8910, 0x1000}, {0x8918, 0x1000}, {0x8928, ~0u}, {0x8930, 0}, {0x8938, 0x100000}, {0x8940, 0x100000}};
        for (const auto& [at, value] : overlay) { w(at, value); w(at + 4, value); }
    }

    void graphics_engine() {
        w(0x400780, table_);
        for (uint32_t at : {0x3210u, 0x3270u, 0x3240u, 0x3244u, 0x3058u, 0x3258u, 0x2504u, 0x2508u, 0x250Cu, 0x3228u, 0x2410u, 0x2420u}) w(at, 0);
        const uint32_t agp = r(0x184C);
        w(0x184C, agp & 0xFFFFFDFF & 0xFFFFFEFF);
        w(0x184C, agp);
        w(0x600100, 1);
        w(0x600140, 1);
        w(0x400720, 0);
        w(0x200, r(0x200) & 0xFFFFEFFF);                            // off and on: the graphics engine forgets everything
        w(0x200, r(0x200) | 0x00001000);
        w(0x400080, 0);
        w(0x400084, 0x00118700);
        w(0x400880, 0x0008CFFF);
        w(0x40008C, 0xF3DE0479);
        w(0x400090, 0);
        w(0x400094, 4);
        w(0x400B80, r(0x1218) & 0x100 ? 0x45EAD10F : 0x45EAD10E);
        w(0x400B84, 0);
        w(0x400B88, 0);
        w(0x400098, 0x78);
        w(0x40009C, 0x40);
        w(0x400780, table_);
        wait_graphics();
        copy_tiles();
        for (uint32_t at : {0x40014Cu, 0x400150u, 0x400154u, 0x400158u}) w(at, 0);
        w(0x400144, 0x10000000);
        w(0x400764, 0x08000000);
        load_context(kNone);
        w(0x400100, ~0u);
        w(0x400140, ~0u);
    }

    void fifo_off() {
        w(0x3224, 0x000F0078);
        w(0x2044, 0x0101FFFF);
        w(0x2040, 255);
        for (uint32_t at : {0x2500u, 0x3000u, 0x3050u, 0x3200u, 0x3250u, 0x3220u}) w(at, 0);
        change_channel(1);
        w(0x3210, 0);
        w(0x3270, 0);
        w(0x3250, 1);
        w(0x3200, 1);
        w(0x2500, 1);
        w(0x2500, 0);
        w(0x2100, ~0u);
        w(0x2140, 0x01111111);
    }

    void memory_objects() {
        for (uint32_t handle : {3u, 5u, 4u, 9u, 10u, 11u}) memory_object(handle, handle == 5 ? 2 : handle == 4 ? 3 : 0x3D, 0, kLimit);
        memory_object(2, 3, 0x80000000 | kNotes2, 0x1F);
        memory_object(7, 0x3D, 0x80000000 | kNotes7, 0x1F);
        memory_object(12, 0x3D, 0x80000000, 0x10000000);
        memory_object(8, 0x3D, 0x80000000 | kNotes8, 0x20);
        memory_object(6, 2, 0, kLimit);
    }

    // Channel 0: its context and record in instance memory, then its registers.
    void channel() {
        context_ = take(0x37F);
        r(0x2500);
        w(0x2500, 0);
        for (uint32_t n = 0; n < 0x37F0; n += 4) w(0x700000 + (context_ << 4) + n, 0);
        w(0x700000 + (table_ << 4), context_);
        constexpr uint32_t kRecord = 0x711000;
        for (uint32_t n = 0; n < 16; ++n) w(kRecord + 4 * n, 0);
        w(kRecord + 0x0C, instances_[6]);
        w(kRecord + 0x14, ((128 >> 3) - 1) << 3 | ((128 >> 5) - 1) << 13 | 8 << 16);         // fetches: at 128 bytes free, 128 bytes each, 8 on the way
        w(0x2504, 1);
        w(0x3200, 0);
        w(0x3250, 0);
        w(0x3204, 0);
        w(0x3204, r(0x3204) | 0x100);
        w(0x3240, 0);
        w(0x3244, 0);
        w(0x322C, r(kRecord + 0x0C));
        w(0x3230, 0);
        w(0x3228, 0);
        w(0x3280, 0);
        w(0x3224, r(kRecord + 0x14));
        w(0x3220, 1);
        w(0x3250, 1);
        w(0x3200, 1);
        w(0x2500, 1);
    }

    void graphics_objects() {
        for (uint32_t handle : {6u, 12u, 2u, 7u, 4u, 5u, 3u, 9u, 10u, 11u, 8u}) name(handle, 0);
        const uint32_t inst = take(0x33);
        fill_context();
        graphics_object(13, inst, 0x97, 0xA00);
        graphics_object(14, take(1), 0x01000039, 0);
        graphics_object(16, take(1), 0x9F, 0);
        graphics_object(17, take(1), 0x62, 0);
        for (uint32_t handle : {13u, 14u, 16u, 17u}) name(handle, 1);
    }

    // The first word that the chip reads is at address 0: a jump into the pushbuffer.
    void start_pushbuffer() {
        machine_.ram().write32(0, (kPushbuffer & 0x0FFFFFFF) + 1);
        told_ = put_ = kPushbuffer;
        tell(put_);
        wait([&] { return r(0x800044) == kPushbuffer; });
        machine_.ram().write32(0, 0xFFFFFFFF);
    }

    bool idle() { return r(0x800044) == (put_ & 0x03FFFFFF) && !r(0x400700); }
    void wait_idle() { wait([&] { return idle(); }); chip_.finish(); }

    // ---- words
    void push(uint32_t subchannel, uint32_t method, std::initializer_list<uint32_t> words) {
        word(methods(subchannel, method, uint32_t(words.size())));
        for (uint32_t v : words) word(v);
    }
    void end() {
        while (word_by_word_ && told_ + 4 < put_) tell(told_ += 4);
        tell(told_ = put_);
    }
    void rewind() {
        word((kPushbuffer & 0x0FFFFFFF) + 1);
        told_ = put_ = kPushbuffer;
        tell(put_);
        wait([&] { return r(0x800044) == kPushbuffer; });
    }

    // A region of memory that the console reads and writes in tiles, for speed. Nothing of it can be seen from here but that the copies of its registers agree.
    void assign_tile(uint32_t index, uint32_t address, uint32_t bytes, uint32_t pitch, uint32_t flags) {
        wait([&] {
            if ((r8(0x3214) & 0x10) && (r8(0x2400) & 0x10) && !(r8(0x3220) & 0x10)) return true;
            fifo();
            return false;
        });
        const uint32_t push = r(0x3220);
        w(0x3220, 0);
        wait([&] { return !(r8(0x3220) & 0x10); });
        const uint32_t words[3] = {address | 2 | (flags & 1), address + bytes - 1, pitch};
        for (uint32_t n = 0; n < 3; ++n) tile_word(0x100240 + 16 * index + 4 * n, 0x400900 + 16 * index + 4 * n, 0x10 + 0x20 * n + 4 * index, words[n]);
        if (flags & 0x80000000) tile_word(0x100300 + 4 * index, 0x400980 + 4 * index, 0x90 + 4 * index, 0x80000000 | (flags & 0x04000000));
        w(0x3220, push);
    }
    void window(uint32_t index, uint32_t value) { w(0x400750, index); w(0x400754, value); }

private:
    // A register of the memory controller and its two copies in the graphics engine, one of them behind the window.
    void tile_word(uint32_t controller, uint32_t engine, uint32_t inside, uint32_t value) {
        wait_graphics();
        w(controller, value);
        w(engine, value);
        window(0xEA0000 | inside, value);
        if (r(controller) != r(engine)) ++errors;
    }
    void word(uint32_t value) { machine_.ram().write32(put_, value); put_ += 4; }
    void tell(uint32_t put) {
        w(0x100410, r(0x100410) | 0x10000);                         // what the processor has written is in memory before the chip is told of it
        wait([&] { return !(r(0x100410) & 0x10000); });
        w(0x800040, put & 0x03FFFFFF);
    }

    uint32_t take(uint32_t blocks) { const uint32_t at = free_; free_ += blocks; return at; }

    void memory_object(uint32_t handle, uint32_t klass, uint32_t base, uint32_t limit) {
        const bool window = (base & 0xF0000000) == 0x80000000;      // an address of the processor
        const uint32_t inst = instances_[handle] = take(1), at = 0x700000 + (inst << 4), address = window ? base & 0x03FFFFFF : base;
        w(at + 8, address | 3);
        w(at + 12, address | 3);
        w(at, klass | 0xB000 | (window ? 0x20000 : 0));
        w(at + 4, limit);
    }
    void graphics_object(uint32_t handle, uint32_t inst, uint32_t word0, uint32_t word1) {
        instances_[handle] = inst;
        const uint32_t at = 0x700000 + (inst << 4);
        w(at, word0);
        w(at + 4, word1);
        w(at + 8, 0);
        w(at + 12, 0);
    }
    void name(uint32_t handle, uint32_t engine) {
        const uint32_t entry = ((handle >> 11 ^ handle) >> 11) ^ handle;
        w(0x710000 + 8 * entry, handle);
        w(0x710000 + 8 * entry + 4, 0x80000000 | engine << 16 | (instances_[handle] & 0xFFFF));
    }

    void change_channel(uint32_t channel) {
        const uint32_t caches = r(0x2500), push = r(0x3200), pull = r(0x3250);
        w(0x2500, 0);
        w(0x3200, 0);
        w(0x3250, 0);
        static constexpr uint32_t kSaved[] = {0x3240, 0x3244, 0x3248, 0x322C, 0x3228, 0x3224, 0x3280, 0x3254, 0x3268, 0x3264, 0x3260, 0x326C, 0x324C};
        const uint32_t old = r(0x3204) & 0x1F;
        for (uint32_t n = 0; n < std::size(kSaved); ++n) w(0x711000 + 64 * old + 4 * n, r(kSaved[n]));
        if (r(0x3204) & 0x100) w(0x2508, (r(0x2508) & ~(1u << old)) | (r(0x3240) != r(0x3244) ? 1u << old : 0));
        w(0x3204, channel);
        for (uint32_t n = 0; n < std::size(kSaved); ++n) w(kSaved[n], r(0x711000 + 64 * channel + 4 * n));
        w(0x204C, 0x001FFFFF);
        w(0x3250, pull);
        w(0x3200, push);
        w(0x2500, caches);
    }

    void copy(uint32_t from, uint32_t to, uint32_t inside) {
        const uint32_t value = r(from);
        w(to, value);
        window(0xEA0000 | inside, value);
    }
    void copy_tiles() {
        for (uint32_t tile = 0; tile < 8; ++tile)
            for (uint32_t part = 0; part < 3; ++part) copy(0x100240 + 16 * tile + 4 * part, 0x400900 + 16 * tile + 4 * part, 0x10 + 0x20 * part + 4 * tile);
        const uint32_t pitch = r(0x100248 + 16 * 7);
        for (uint32_t n = 0; n < 32; ++n) {                         // 32 words where there are 8, and the last tile's pitch behind the window, as the original does
            w(0x400980 + 4 * n, r(0x100300 + 4 * n));
            window(0xEA0090 + 4 * n, pitch);
        }
        copy(0x100324, 0x4009A0, 0x0C);
        copy(0x100200, 0x4009A4, 0x00);
        copy(0x100204, 0x4009A8, 0x04);
    }

    // What the graphics engine finds when it takes the context in for the first time. The program memory and the constants lie in it with the four words of a row backwards.
    void fill_context() {
        const uint32_t at = 0x700000 + (context_ << 4);
        w(at, r(at) | 1);
        struct Fill { uint32_t first, last, value; };
        static constexpr Fill kFills[] = {
            {0x33C, 0x33C, 0xFFFF0000}, {0x3A0, 0x3A4, 0x0FFF0000}, {0x47C, 0x47C, 0x00000101}, {0x490, 0x490, 0x00000111}, {0x4A8, 0x4A8, 0x44400000}, {0x4D4, 0x4E0, 0x00030303},
            {0x4F4, 0x500, 0x00080000}, {0x50C, 0x518, 0x01012000}, {0x51C, 0x528, 0x000105B8}, {0x52C, 0x538, 0x00080008}, {0x55C, 0x598, 0x07FF0000}, {0x5A4, 0x5A4, 0x4B7FFFFF},
            {0x5FC, 0x5FC, 0x00000001}, {0x604, 0x604, 0x00004000}, {0x610, 0x610, 0x00000001}, {0x618, 0x618, 0x00040000}, {0x61C, 0x61C, 0x00010000},
            {0x3024, 0x3024, 0x000FE000}, {0x30A0, 0x30A0, 0x000003F8}, {0x33FC, 0x33FC, 0x002FE000}, {0x341C, 0x3438, 0x001C527C}};
        for (const Fill& f : kFills) for (uint32_t n = f.first; n <= f.last; n += 4) w(at + n, f.value);
        // An instruction in every other slot: the original moves on by two rows a turn.
        for (uint32_t n = 0x1A9C; n < 0x231C; n += 32) { w(at + n, 0x10700FF9); w(at + n + 4, 0x0436086C); w(at + n + 8, 0x000C001B); w(at + n + 12, 0); }
        static constexpr float kRows[][5] = {{0x38, 1, 0, 0, 0}, {0x39, 0, 1, 0, 0}, {0x3C, 2, 1, 0.5f, 0}, {0x3D, 2, 1, 0, -1}, {0x3E, 0, -1, 0, 0}};
        for (const auto& row : kRows) for (uint32_t n = 0; n < 4; ++n) w(at + 0x231C + 16 * uint32_t(row[0]) + 4 * n, bits(row[1 + n]));
    }

    const bool word_by_word_;
    uint32_t free_ = 0, table_ = 0;
    uint32_t put_ = 0, told_ = 0;
    std::array<uint32_t, 32> instances_{};
};

}  // namespace xbox_test
