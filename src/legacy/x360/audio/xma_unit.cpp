// Model of the Xbox 360 XMA unit (see xma_unit.hpp). Decoding is nue_xma_* of nue::audio; this file is contexts, buffers, rings, loops and threads.
//
// Context layout and register addresses: public knowledge, checked against Xenia Canary's xma_context.h (BSD-3-Clause, read, not copied) and against what the XDK's
// audio library does with them inside a real game.
//
// Time line. A context position is a frame and a 128-sample subframe. The transform overlaps: the sound of the subframes 2 and 3 of a frame is only complete when
// the next frame is decoded (NUE_XMA_POSITION_DELAY). So decoding frame f delivers subframes 2, 3 of frame f-1 and 0, 1 of frame f, and where no next frame
// follows (loop end, last frame of a sound) the decoder's tail completes the last two. That makes loops seamless: what is played is exactly start skip .. end subframe.
#include "nue_legacy/x360/xma_unit.hpp"

#include "nue/audio_codec.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>
#include <utility>
#include <vector>

namespace nue::legacy::x360 {
namespace {

constexpr uint32_t kPacketBytes = NUE_XMA_PACKET_BYTES, kPacketBits = kPacketBytes * 8, kHeaderBits = NUE_XMA_PACKET_HEADER_BITS, kPayload = kPacketBytes - 4;
constexpr uint32_t kSub = NUE_XMA_SUBFRAME_SAMPLES, kFrame = NUE_XMA_FRAME_SAMPLES, kCarry = kSub - (NUE_XMA_POSITION_DELAY - kSub);      // 64
constexpr uint32_t kRingBlock = 256;                               // bytes: one subframe of one channel
constexpr uint32_t kFramesPerTurn = 4;                             // then the next context gets its turn

inline uint32_t swap32(uint32_t v) { return __builtin_bswap32(v); }
inline uint32_t to_guest(uint32_t v) { return std::endian::native == std::endian::little ? swap32(v) : v; }

// A bit field of the context.
struct Field {
    uint32_t word, shift, bits;
    constexpr uint32_t mask() const { return ((1u << bits) - 1) << shift; }
    constexpr uint32_t of(const uint32_t* w) const { return (w[word] >> shift) & ((1u << bits) - 1); }
};
constexpr Field kPackets[2] = {{0, 0, 12}, {1, 0, 12}}, kInputValid[2] = {{0, 20, 1}, {0, 21, 1}};
constexpr Field kLoopCount{0, 12, 8}, kRingBlocks{0, 22, 5}, kRingWrite{0, 27, 5};
constexpr Field kLoopEndSub{1, 12, 2}, kLoopSkip{1, 17, 3}, kSubframe{1, 24, 3}, kRate{1, 27, 2}, kStereo{1, 29, 1}, kOutputValid{1, 31, 1};
constexpr Field kReadOffset{2, 0, 26}, kLoopStart{3, 0, 26}, kLoopEnd{4, 0, 26}, kMetadata{4, 26, 5}, kCurrent{4, 31, 1};
constexpr uint32_t kInputWord[2] = {5, 6}, kOutputWord = 7, kWords = 10;
constexpr Field kRingRead{9, 0, 5};
constexpr uint32_t kRates[4] = {24000, 32000, 44100, 48000}, kLoopForever = 255;

// The large part of what a sound needs, about 10 KB. Only contexts that play have one.
struct Voice {
    nue_xma_decoder dec = nullptr;
    // The last kCarry samples of the previous frame, then the frame: that is its subframes 2 and 3 and ours 0 and 1, one after the other.
    alignas(16) int16_t line[(kCarry + kFrame) * 2];
    alignas(16) int16_t pcm[6 * kSub * 2];                         // the subframes to deliver when it is not just those four
    const int16_t* out;                                            // line or pcm
    uint8_t held[2 * kPayload + 8];

    static std::unique_ptr<Voice> create() {
        std::unique_ptr<Voice> v(new (std::nothrow) Voice);
        if (v && nue_xma_decoder_create(48000, 2, &v->dec) != NUE_OK) v.reset();
        return v;
    }
    Voice() {}
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;
    ~Voice() { nue_xma_decoder_destroy(dec); }
};

// The unit's own memory of one context. Only the thread in work() uses it, except `running`, which clear() takes away.
struct Slot {
    std::unique_ptr<Voice> v;
    uint32_t rate = ~0u, channels = 0;
    std::atomic<bool> running{false};                              // the rest describes what the context showed when we left it
    bool drained = false;                                          // ... with both inputs used up: the game chooses where the next one starts
    uint32_t left_offset = 0, left_current = 0, left_write = 0, left_input = 0;

    bool have_prev = false;                                        // subframes 2 and 3 of the last frame wait for the next one
    uint32_t prev_first = 0, prev_last = 3;                        // which of its subframes are to be played
    uint32_t skip = 0;                                             // subframes to skip in the next frame

    uint32_t ready = 0, delivered = 0;                             // subframes in pcm
    bool advance = false;                                          // once they are delivered, move the context on:
    bool next_swap = false, next_loop = false;                     //   leave the current buffer / a loop was taken
    uint32_t next_packet = 0, next_bit = 0;                        //   where the next frame starts, counted from the current buffer or, with next_swap, the other

    uint32_t partial = 0, partial_bit = 0, partial_packet = 0;     // bytes of a frame whose buffer ended before the next one was there, and where it goes on
};

}  // namespace

struct XmaUnit::Impl {
    Desc d;
    std::atomic<uint32_t> array{0};
    std::vector<Slot> slots;
    std::atomic<uint32_t> enabled[kGroups];
    std::atomic<uint32_t> kicked[kGroups];                         // kicked since work() last looked
    std::atomic<uint8_t> last_read[kMaxContexts];                  // ring read offset at the last kick, + 1; 0 = no kick yet
    uint32_t again[kGroups] = {};                                  // got somewhere last time: there may be more to do
    bool timed_out = false;                                        // nobody was in a hurry since the last work()
    std::atomic<uint32_t> inside{~0u};                             // context the worker is in
    std::atomic<uint32_t> signal{0}, sleepers{0};
    uint32_t seen = 0;
    std::mutex mu;
    std::condition_variable cv;
    std::atomic<uint64_t> frames{0}, corrupt{0}, loops{0}, bad{0}, wakes{0}, voices{0};
    uint8_t joined[3 * kPayload + 8];

    uint8_t* host(uint32_t physical, uint64_t bytes) const {
        const uint64_t a = physical & 0x1FFFFFFFu;
        return a != 0 && a + bytes <= d.physical_bytes ? d.physical + a : nullptr;
    }
    uint32_t* context(uint32_t i) const {
        const uint32_t a = array.load(std::memory_order_acquire);
        return a ? reinterpret_cast<uint32_t*>(host(a + i * kContextBytes, kContextBytes)) : nullptr;
    }
    static void load(const uint32_t* c, uint32_t* w) { for (uint32_t i = 0; i < kWords; ++i) w[i] = to_guest(__atomic_load_n(c + i, __ATOMIC_ACQUIRE)); }
    static void refresh(const uint32_t* c, uint32_t* w, uint32_t word) { w[word] = to_guest(__atomic_load_n(c + word, __ATOMIC_SEQ_CST)); }
    // Changes only the masked bits, whatever the game does to the rest of the word meanwhile. `w` is our copy.
    static void update(uint32_t* c, uint32_t* w, uint32_t word, uint32_t mask, uint32_t value) {
        const uint32_t m = to_guest(mask), v = to_guest(value & mask);
        uint32_t old = __atomic_load_n(c + word, __ATOMIC_RELAXED);
        while (!__atomic_compare_exchange_n(c + word, &old, (old & ~m) | v, true, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) {}
        w[word] = (w[word] & ~mask) | (value & mask);
    }
    static void set(uint32_t* c, uint32_t* w, Field f, uint32_t value) { update(c, w, f.word, f.mask(), value << f.shift); }

    void take(uint32_t group, uint32_t bits) {                     // on return the worker is out of these contexts and stays out
        enabled[group].fetch_and(~bits, std::memory_order_seq_cst);
        for (uint32_t spins = 0;; ++spins) {
            const uint32_t i = inside.load(std::memory_order_seq_cst);
            if (i == ~0u || i / kContextsPerGroup != group || !((bits >> (i % kContextsPerGroup)) & 1)) return;
            if (spins > 64) std::this_thread::yield();
        }
    }
    // The ring of a context: its size, how many blocks of samples it holds and where the game reads. false: the context makes no sense.
    bool ring(uint32_t i, uint32_t& held, uint32_t& blocks, uint32_t& read) const {
        const uint32_t* c = i < slots.size() ? context(i) : nullptr;
        if (!c) return false;
        uint32_t w[kWords];
        refresh(c, w, 0); refresh(c, w, 1); refresh(c, w, kRingRead.word);
        const uint32_t write = kRingWrite.of(w);
        blocks = kRingBlocks.of(w); read = kRingRead.of(w);
        if (read >= blocks || write >= blocks) return false;
        held = kOutputValid.of(w) ? (write + blocks - read) % blocks : blocks;
        return true;
    }
    // Can context i do without the unit until its next kick? A game takes about the same amount every time; when three times that and half a ring are left the
    // kick costs no wake-up, and the first context that has less wakes the thread for all that have piled up.
    bool can_wait(uint32_t i) {
        uint32_t held, blocks, read;
        if (!ring(i, held, blocks, read)) return false;
        const uint32_t last = last_read[i].exchange(uint8_t(read + 1), std::memory_order_relaxed);
        return last != 0 && last <= blocks && 2 * held >= blocks && held >= 3 * ((read + 1 + blocks - last) % blocks);
    }
    void notify() {
        signal.fetch_add(1, std::memory_order_seq_cst);
        if (sleepers.load(std::memory_order_seq_cst)) { wakes.fetch_add(1, std::memory_order_relaxed); { std::lock_guard<std::mutex> l(mu); } cv.notify_all(); }
    }

    bool restart(Slot& s, const uint32_t* w);
    void finish(Slot& s, uint32_t* c, uint32_t* w);
    void leave_buffer(Slot& s, uint32_t* c, uint32_t* w, uint32_t packet, uint32_t bit);
    void remember(Slot& s, const uint32_t* w);
    bool same_sound(const Slot& s, const uint32_t* w);
    bool deliver(Slot& s, uint32_t* c, uint32_t* w);
    void put(Slot& s, const int16_t* pcm, uint32_t subframes);
    void emit(Slot& s, uint32_t first, uint32_t last, bool more);
    void emit_tail(Slot& s);
    enum class Step { kDecoded, kMoved, kNothing };
    Step decode(Slot& s, uint32_t* c, uint32_t* w);
    bool process(uint32_t i);
};

// A new sound, or the game moved the position: nothing of the old one goes on.
// false: no memory for it.
bool XmaUnit::Impl::restart(Slot& s, const uint32_t* w) {
    if (!s.v) {                                                    // the voice of a context that was cleared, or a new one
        for (Slot& o : slots) if (o.v && !o.running.load(std::memory_order_acquire)) { s.v = std::move(o.v); break; }
        if (!s.v) {
            if (!(s.v = Voice::create())) return false;
            voices.fetch_add(1, std::memory_order_relaxed);
        }
    }
    const uint32_t rate = kRates[kRate.of(w)], channels = kStereo.of(w) + 1;
    s.rate = rate; s.channels = channels;
    nue_xma_decoder_configure(s.v->dec, rate, channels);
    s.running = true; s.drained = false; s.have_prev = false; s.advance = false;
    s.ready = s.delivered = 0; s.partial = 0;
    s.skip = std::min(kSubframe.of(w), 4u);
    return true;
}

// What we leave in the context. Anything else there next time is the game's doing: it started another sound or moved the position.
void XmaUnit::Impl::remember(Slot& s, const uint32_t* w) {
    s.left_offset = kReadOffset.of(w); s.left_current = kCurrent.of(w); s.left_write = kRingWrite.of(w);
    s.left_input = w[kInputWord[s.left_current]];
}
bool XmaUnit::Impl::same_sound(const Slot& s, const uint32_t* w) {
    if (!s.running || s.rate != kRates[kRate.of(w)] || s.channels != kStereo.of(w) + 1 || kRingWrite.of(w) != s.left_write) return false;
    // With the input used up the game chooses the offset for the buffer it brings: the first frame of its first packet, or it is a new position.
    if (s.drained) return kSubframe.of(w) == 0 && kReadOffset.of(w) < kPacketBits;
    const uint32_t cur = kCurrent.of(w);
    return kReadOffset.of(w) == s.left_offset && cur == s.left_current && w[kInputWord[cur]] == s.left_input;
}

// The current input buffer is used up. Its valid bit goes last: when the game sees it, everything else is up to date.
void XmaUnit::Impl::leave_buffer(Slot& s, uint32_t* c, uint32_t* w, uint32_t packet, uint32_t bit) {
    const uint32_t cur = kCurrent.of(w);
    set(c, w, kReadOffset, packet * kPacketBits + std::max(bit, kHeaderBits));
    set(c, w, kCurrent, cur ^ 1);
    set(c, w, kInputValid[cur], 0);
    s.drained = !kInputValid[cur ^ 1].of(w);
}

// Everything decoded is in the ring: show the position after the frame.
void XmaUnit::Impl::finish(Slot& s, uint32_t* c, uint32_t* w) {
    s.ready = s.delivered = 0;
    if (!s.advance) return;
    s.advance = false;
    set(c, w, kSubframe, 0);
    if (s.next_loop) {
        const uint32_t n = kLoopCount.of(w);
        if (n && n != kLoopForever) set(c, w, kLoopCount, n - 1);
        loops.fetch_add(1, std::memory_order_relaxed);
    }
    if (s.next_swap) leave_buffer(s, c, w, s.next_packet, s.next_bit);
    else set(c, w, kReadOffset, s.next_packet * kPacketBits + std::max(s.next_bit, kHeaderBits));
}

// Moves decoded subframes to the ring; true if there was room for any.
bool XmaUnit::Impl::deliver(Slot& s, uint32_t* c, uint32_t* w) {
    refresh(c, w, kRingRead.word);                                 // the game may have consumed while we decoded
    refresh(c, w, kOutputValid.word);
    const uint32_t blocks = kRingBlocks.of(w), read = kRingRead.of(w), ch = s.channels;
    uint32_t write = kRingWrite.of(w);
    if (!kOutputValid.of(w) || blocks < ch || write >= blocks || read >= blocks) return false;
    uint8_t* ring = host(w[kOutputWord], uint64_t(blocks) * kRingBlock);
    if (!ring) return false;
    uint32_t room = (read + blocks - write) % blocks;
    if (room == 0) room = blocks;                                  // equal offsets with the ring valid: empty
    const uint32_t n = std::min(room / ch, s.ready - s.delivered);
    if (n == 0) return false;
    const int16_t* p = s.v->out + size_t(s.delivered) * kSub * ch;
    for (uint32_t k = 0; k < n * ch; ++k, p += kRingBlock / 2) {
        uint8_t* out = ring + write * kRingBlock;
        uint16_t t[kRingBlock / 2];
        std::memcpy(t, p, kRingBlock);
        if constexpr (std::endian::native == std::endian::little) for (uint16_t& v : t) v = uint16_t((v << 8) | (v >> 8));
        std::memcpy(out, t, kRingBlock);
        write = write + 1 == blocks ? 0 : write + 1;
    }
    s.delivered += n;
    // Full is "offsets equal and not valid". Offset first: a game that looks in between sees an empty ring for a moment, never blocks that are not there.
    set(c, w, kRingWrite, write);
    if (write == read) {
        set(c, w, kOutputValid, 0);
        refresh(c, w, kRingRead.word);
        if (kRingRead.of(w) != write) set(c, w, kOutputValid, 1);              // consumed without a lock in between: not full any more
    }
    if (s.delivered == s.ready) finish(s, c, w);
    else if (s.advance) set(c, w, kSubframe, std::min(s.delivered, 3u));
    return true;
}

void XmaUnit::Impl::put(Slot& s, const int16_t* pcm, uint32_t subframes) {
    std::memcpy(s.v->pcm + size_t(s.ready) * kSub * s.channels, pcm, size_t(subframes) * kSub * s.channels * sizeof(int16_t));
    s.ready += subframes;
}

// A decoded frame, in line after the carry, whose subframes first..last are to be played. more: emit_tail() follows.
void XmaUnit::Impl::emit(Slot& s, uint32_t first, uint32_t last, bool more) {
    const uint32_t size = kSub * s.channels;
    const int16_t* line = s.v->line;
    if (s.have_prev && s.prev_first <= 2 && s.prev_last == 3 && first == 0 && last > 0 && !more) { s.v->out = line; s.ready = 4; }       // nearly always
    else {
        s.v->out = s.v->pcm;
        if (s.have_prev) for (uint32_t k = 2; k < 4; ++k) if (k >= s.prev_first && k <= s.prev_last) put(s, line + (k - 2) * size, 1);
        for (uint32_t k = 0; k < 2; ++k) if (k >= first && k <= last) put(s, line + (k + 2) * size, 1);
    }
    s.have_prev = true; s.prev_first = first; s.prev_last = last;
}

// Nothing follows the last frame: its subframes 2 and 3 from what the decoder has.
void XmaUnit::Impl::emit_tail(Slot& s) {
    const uint32_t ch = s.channels;
    alignas(16) int16_t two[(kCarry + NUE_XMA_TAIL_SAMPLES) * 2];
    std::memcpy(two, s.v->line + kFrame * ch, kCarry * ch * sizeof(int16_t));
    if (s.ready == 0) s.v->out = s.v->pcm;
    nue_xma_decoder_tail_s16(s.v->dec, two + kCarry * ch);
    for (uint32_t k = 2; k < 4; ++k) if (k >= s.prev_first && k <= s.prev_last) put(s, two + (k - 2) * kSub * ch, 1);
    s.have_prev = false;
}

// Finds and decodes one frame. kMoved: no frame, but the context changed (a buffer was used up); kNothing: no input.
XmaUnit::Impl::Step XmaUnit::Impl::decode(Slot& s, uint32_t* c, uint32_t* w) {
    const uint32_t cur = kCurrent.of(w);
    if (!kInputValid[cur].of(w)) {
        if (!kInputValid[cur ^ 1].of(w)) { s.drained = true; return Step::kNothing; }
        set(c, w, kCurrent, cur ^ 1);
        return Step::kMoved;
    }
    s.drained = false;
    const uint32_t count = kPackets[cur].of(w);
    const uint8_t* in = host(w[kInputWord[cur]], uint64_t(count) * kPacketBytes);
    if (!in || count == 0) {
        if (count) bad.fetch_add(1, std::memory_order_relaxed);
        s.partial = 0;
        leave_buffer(s, c, w, 0, 0);
        return Step::kMoved;
    }
    const uint32_t offset = kReadOffset.of(w);
    uint32_t packet = offset / kPacketBits, bit = offset % kPacketBits;
    nue_xma_packet h{};
    const uint8_t* data = nullptr;
    size_t size = 0;
    uint64_t at = 0;
    uint32_t swap_packet = ~0u;                                    // the frame ends in this packet of the other buffer
    bool whole = false, looped = false;
    if (s.partial) {                                               // does this packet carry the rest of it? If not, it is another sound
        bool rest = s.partial_packet < count;
        if (rest) {
            const uint8_t* p = in + size_t(s.partial_packet) * kPacketBytes;
            nue_xma_parse_packet(p, &h);
            std::memcpy(joined, s.v->held, s.partial);
            std::memcpy(joined + s.partial, p + 4, kPayload);
            const uint32_t len = nue_xma_frame_length(joined, s.partial + kPayload, s.partial_bit);
            const uint64_t end = uint64_t(s.partial_bit) + len, before = uint64_t(s.partial) * 8;
            rest = len && end > before && (h.first_frame_bit ? end - before + kHeaderBits == h.first_frame_bit : true);
        }
        if (!rest) s.partial = 0;
    }
    if (!s.partial) {
        for (;;) {                                                 // the first frame at or after the offset
            if (packet >= count) { leave_buffer(s, c, w, packet - count, 0); return Step::kMoved; }
            nue_xma_parse_packet(in + size_t(packet) * kPacketBytes, &h);
            if (bit < kHeaderBits || (bit == kHeaderBits && h.first_frame_bit != kHeaderBits)) bit = h.first_frame_bit;
            if (bit == 0) { packet += h.skip_packets + 1; continue; }
            const uint8_t* p = in + size_t(packet) * kPacketBytes;
            const uint32_t len = nue_xma_frame_length(p, kPacketBytes, bit);
            if (len == 0 && bit + NUE_XMA_FRAME_LENGTH_BITS <= kPacketBits) { packet += h.skip_packets + 1; bit = 0; continue; }        // end mark
            whole = len && bit + len <= kPacketBits;
            if (whole) { data = p; size = kPacketBytes; at = bit; }
            break;
        }
        looped = kLoopCount.of(w) && kLoopEnd.of(w) == packet * kPacketBits + bit;
    }
    uint32_t next_packet = packet, next_bit = 0;
    if (!whole) {                                                  // join the payloads of its packets
        size_t n;
        uint32_t q, from = cur;
        if (s.partial) { n = s.partial; at = s.partial_bit; std::memcpy(joined, s.v->held, n); q = s.partial_packet; }
        else {
            n = kPacketBytes - bit / 8; at = bit % 8;
            std::memcpy(joined, in + size_t(packet) * kPacketBytes + bit / 8, n);
            q = packet + h.skip_packets + 1;
        }
        const uint8_t* src = in;
        uint32_t src_count = count;
        for (;;) {
            if (q >= src_count) {
                const uint32_t other = cur ^ 1, other_count = kPackets[other].of(w);
                const uint8_t* o = from == cur && kInputValid[other].of(w) && other_count ? host(w[kInputWord[other]], uint64_t(other_count) * kPacketBytes) : nullptr;
                if (!o) {                                          // keep the piece and give the buffer back
                    if (n > sizeof(s.v->held)) { s.partial = 0; corrupt.fetch_add(1, std::memory_order_relaxed); }
                    else { std::memcpy(s.v->held, joined, n); s.partial = uint32_t(n); s.partial_bit = uint32_t(at); }
                    s.partial_packet = q - src_count;
                    if (from != cur) leave_buffer(s, c, w, 0, 0);
                    leave_buffer(s, c, w, 0, 0);
                    return Step::kMoved;
                }
                q -= src_count; from = other; src = o; src_count = other_count;
                continue;
            }
            std::memcpy(joined + n, src + size_t(q) * kPacketBytes + 4, kPayload);
            n += kPayload;
            const uint32_t len = nue_xma_frame_length(joined, n, at);
            if (len == 0 || at + len <= uint64_t(n) * 8) { next_packet = q; break; }
            if (n + kPayload > sizeof(joined)) { next_packet = q; break; }
            nue_xma_parse_packet(src + size_t(q) * kPacketBytes, &h);
            q += h.skip_packets + 1;
        }
        data = joined; size = n;
        if (from != cur) swap_packet = next_packet;
        next_bit = 0;                                              // the header of that packet says where its first frame is
        s.partial = 0;
    }
    int16_t* line = s.v->line;
    const size_t carry = size_t(kCarry) * s.channels, samples = size_t(kFrame) * s.channels;
    if (s.have_prev) std::memcpy(line, line + samples, carry * sizeof(int16_t));
    nue_xma_frame f{};
    const nue_result r = nue_xma_decode_frame_s16(s.v->dec, data, size, at, line + carry, &f);
    if (r == NUE_ERR_END_OF_DATA) std::memset(line + carry, 0, samples * sizeof(int16_t));
    if (r != NUE_OK) corrupt.fetch_add(1, std::memory_order_relaxed);
    frames.fetch_add(1, std::memory_order_relaxed);
    if (kMetadata.of(w) != h.metadata) set(c, w, kMetadata, h.metadata);

    const uint32_t first = s.skip, last = looped ? kLoopEndSub.of(w) : 3;
    s.skip = 0;
    emit(s, first, last, looped || f.trim_end);
    s.advance = true; s.next_swap = s.next_loop = false;
    if (looped) {
        emit_tail(s);                                              // the decoder keeps its overlap: a loop start without skipped subframes blends with it
        s.next_loop = true; s.next_packet = kLoopStart.of(w) / kPacketBits; s.next_bit = kLoopStart.of(w) % kPacketBits;
        s.skip = std::min(kLoopSkip.of(w), 4u);
    } else {
        if (f.trim_end) { emit_tail(s); nue_xma_decoder_reset(s.v->dec); }          // only the last frame of a sound has it
        if (whole && f.more) next_bit = bit + f.length_bits;
        else if (whole) { next_packet = packet + h.skip_packets + 1; next_bit = 0; }
        if (swap_packet != ~0u) { s.next_swap = true; next_packet = swap_packet; }
        else if (next_packet >= count) { s.next_swap = true; next_packet -= count; next_bit = 0; }
        s.next_packet = next_packet; s.next_bit = next_bit;
    }
    if (s.ready == 0) finish(s, c, w);
    return Step::kDecoded;
}

bool XmaUnit::Impl::process(uint32_t i) {
    uint32_t* c = context(i);
    if (!c) return false;
    const uint32_t group = i / kContextsPerGroup, bit = 1u << (i % kContextsPerGroup);
    Slot& s = slots[i];
    bool progress = false;
    uint32_t w[kWords];
    for (uint32_t turn = 0; turn < kFramesPerTurn; ++turn) {
        if (!(enabled[group].load(std::memory_order_seq_cst) & bit)) break;        // the game is waiting in lock()
        load(c, w);
        if (!same_sound(s, w)) {
            if (!(kInputValid[0].of(w) | kInputValid[1].of(w))) break;             // nothing to start with
            if (!restart(s, w)) break;
            remember(s, w);
        }
        bool any = false;
        if (s.ready) any = deliver(s, c, w);
        if (s.ready == 0) {
            Step step;
            uint32_t moves = 0;
            while ((step = decode(s, c, w)) == Step::kMoved && ++moves < 4) {}
            any = any || step != Step::kNothing;
            // The input ended without a mark in the last frame and the ring ran dry: play what is left. If more input comes after all, the length stays right.
            if (step == Step::kNothing && s.have_prev && !s.partial && kOutputValid.of(w) && kRingRead.of(w) == kRingWrite.of(w)) emit_tail(s);
            if (s.ready && deliver(s, c, w)) any = true;
        }
        remember(s, w);
        if (!any) break;
        progress = true;
    }
    return progress;
}

// ------------------------------------------------------------------------------------------------------------------------- interface

XmaUnit::XmaUnit(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
XmaUnit::~XmaUnit() = default;

std::unique_ptr<XmaUnit> XmaUnit::create(const Desc& desc) {
    if (!desc.physical || desc.context_count == 0 || desc.context_count > kMaxContexts) return nullptr;
    auto impl = std::make_unique<Impl>();
    impl->d = desc;
    impl->array = desc.context_array;
    for (uint32_t g = 0; g < kGroups; ++g) impl->enabled[g] = impl->kicked[g] = 0;
    for (auto& e : impl->last_read) e = 0;
    impl->slots = std::vector<Slot>(desc.context_count);
    return std::unique_ptr<XmaUnit>(new XmaUnit(std::move(impl)));
}

void XmaUnit::set_context_array(uint32_t a) { impl_->array.store(a & 0x1FFFFFFFu, std::memory_order_release); }

void XmaUnit::kick(uint32_t group, uint32_t bits) {
    if (group >= kGroups || !bits) return;
    Impl& u = *impl_;
    u.enabled[group].fetch_or(bits, std::memory_order_seq_cst);
    u.kicked[group].fetch_or(bits, std::memory_order_seq_cst);
    bool now = false;
    for (uint32_t b = bits; b; b &= b - 1) now = !u.can_wait(group * kContextsPerGroup + uint32_t(std::countr_zero(b))) || now;
    if (now) u.notify();
}

void XmaUnit::lock(uint32_t group, uint32_t bits) { if (group < kGroups && bits) impl_->take(group, bits); }

void XmaUnit::clear(uint32_t group, uint32_t bits) {
    if (group >= kGroups || !bits) return;
    impl_->take(group, bits);
    for (; bits; bits &= bits - 1) {
        const uint32_t i = group * kContextsPerGroup + uint32_t(std::countr_zero(bits));
        if (i >= impl_->slots.size()) break;
        impl_->slots[i].running = false;
        impl_->last_read[i].store(0, std::memory_order_relaxed);
        uint32_t* c = impl_->context(i);
        if (!c) continue;
        uint32_t w[kWords];
        Impl::load(c, w);
        Impl::update(c, w, 0, kInputValid[0].mask() | kInputValid[1].mask() | kRingWrite.mask(), 0);
        Impl::update(c, w, 1, kOutputValid.mask() | kSubframe.mask(), 0);
        Impl::set(c, w, kReadOffset, kHeaderBits);
        Impl::set(c, w, kRingRead, 0);
    }
}

bool XmaUnit::write_register(uint32_t address, uint32_t value) {
    if (address == kRegContextArray) { set_context_array(swap32(value)); return true; }
    auto group = [&](uint32_t base) { return address >= base && address < base + 4 * kGroups && !(address & 3); };
    const uint32_t bits = swap32(value);
    if (group(kRegKick)) { kick((address - kRegKick) / 4, bits); return true; }
    if (group(kRegLock)) { lock((address - kRegLock) / 4, bits); return true; }
    if (group(kRegClear)) { clear((address - kRegClear) / 4, bits); return true; }
    return false;
}

uint32_t XmaUnit::read_register(uint32_t address) const { return address == kRegContextArray ? swap32(impl_->array.load(std::memory_order_acquire)) : 0; }

bool XmaUnit::work() {
    Impl& u = *impl_;
    u.seen = u.signal.load(std::memory_order_seq_cst);
    const bool idle = std::exchange(u.timed_out, false);
    uint32_t todo[kGroups], any = 0;
    for (uint32_t g = 0; g < kGroups; ++g) {
        todo[g] = std::exchange(u.again[g], 0);
        if (!idle && u.kicked[g].load(std::memory_order_relaxed)) todo[g] |= u.kicked[g].exchange(0, std::memory_order_seq_cst);
        any |= todo[g];
    }
    // No kicks: look at all of them, a game may also take samples without one. After a wait that nothing ended, only at those with less than half a ring.
    bool progress = false;
    for (uint32_t g = 0; g < kGroups; ++g)
        for (uint32_t bits = (any ? todo[g] : ~0u) & u.enabled[g].load(std::memory_order_acquire); bits; bits &= bits - 1) {
            const uint32_t i = g * kContextsPerGroup + uint32_t(std::countr_zero(bits));
            if (i >= u.slots.size()) break;
            if (idle && !any) { uint32_t held, blocks, read; if (u.ring(i, held, blocks, read) && 2 * held >= blocks) continue; }
            u.inside.store(i, std::memory_order_seq_cst);          // then look at `enabled` again: take() does the two in the opposite order
            if (u.process(i)) { progress = true; u.again[g] |= 1u << (i % kContextsPerGroup); }
            u.inside.store(~0u, std::memory_order_seq_cst);
        }
    return progress;
}

bool XmaUnit::wait(uint32_t milliseconds) {
    Impl& u = *impl_;
    std::unique_lock<std::mutex> l(u.mu);
    u.sleepers.fetch_add(1, std::memory_order_seq_cst);
    const bool woken = u.cv.wait_for(l, std::chrono::milliseconds(milliseconds), [&] { return u.signal.load(std::memory_order_seq_cst) != u.seen; });
    u.sleepers.fetch_sub(1, std::memory_order_seq_cst);
    u.timed_out = !woken;
    return woken;
}

void XmaUnit::wake() { impl_->notify(); }

XmaUnit::Stats XmaUnit::stats() const { return {impl_->frames.load(), impl_->corrupt.load(), impl_->loops.load(), impl_->bad.load(), impl_->wakes.load(), impl_->voices.load()}; }

}  // namespace nue::legacy::x360
