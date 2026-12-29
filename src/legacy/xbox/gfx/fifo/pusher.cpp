// The pusher: reads the words of the pushbuffer from get to put and takes them apart into methods.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

enum : uint32_t { kErrorCall = 1, kErrorReturn = 3, kErrorCommand = 4, kErrorProtection = 6 };         // in the top bits of the state register
constexpr uint32_t kSuspended = 0x1000;                             // of 0x3220
constexpr uint32_t kLoops = 64;                                     // jumps without a method between them: the pushbuffer has nothing but a loop

}  // namespace

// What the registers and the interrupts say about going on. Also the end of the stops that a method asked for.
bool Fifo::may_run() {
    const Registers& r = chip_.pfifo;
    const uint32_t push = r.get(kFifoDmaPush), push1 = r.get(kFifoPush1);
    if (!(r.get(kFifoPush0) & 1) || !(r.get(kFifoPull0) & 1) || !(push & 1) || (push & kSuspended)) return false;
    if (!(push1 & 0x100) && !(r.get(kFifoMode) >> (push1 & 0x1F) & 1)) return false;                    // not a channel with a pushbuffer
    if (!(chip_.pgraph.get(kGraphFifo) & 1)) return false;
    if (chip_.pgraph.get(kGraphStatusBits) & held_) return false;
    held_ = 0;
    if (stalled_) {
        const uint32_t surface = chip_.pgraph.get(kGraphSurface);
        if (flip_read(surface) == flip_write(surface)) return false;
        stalled_ = false;
    }
    stopped_ = false;
    return true;
}

void Fifo::load() {
    const Registers& r = chip_.pfifo;
    const uint32_t state = r.get(kFifoDmaState), subroutine = r.get(kFifoSubroutine);
    get_ = r.get(kFifoGet) & kAddressMask;
    same_method_ = state & 1;
    state_method_ = state & 0x1FFC;
    state_subchannel_ = state >> 13 & 7;
    count_ = state >> 18 & 0x7FF;
    error_ = state >> 29;
    in_call_ = subroutine & 1;
    return_to_ = subroutine & kAddressMask;
    const KelvinState::Dma memory = chip_.memory_object((r.get(kFifoDmaInstance) & 0xFFFF) << 4);
    base_ = memory.base;
    limit_ = memory.limit;
    page_number_ = ~0u;                                             // the page may have moved in the host since
}

void Fifo::store() {
    Registers& r = chip_.pfifo;
    r.set(kFifoDmaState, (same_method_ ? 1 : 0) | state_method_ | state_subchannel_ << 13 | count_ << 18 | error_ << 29);
    r.set(kFifoSubroutine, return_to_ | (in_call_ ? 1 : 0));
    r.set(kFifoGet, get_);
}

bool Fifo::fetch(uint32_t& word) {
    if (get_ > limit_ || limit_ - get_ < 3) return false;
    const uint32_t physical = (base_ + get_) & 0x07FFFFFF;
    if (physical >> 12 != page_number_) {
        page_number_ = physical >> 12;
        page_ = chip_.host.ram().at(physical & ~0xFFFu, 0x1000);
    }
    if (!page_) return false;
    std::memcpy(&word, page_ + (physical & 0xFFC), 4);
    return true;
}

// The word stays where it is: get points to it, and the interrupt routine decides what becomes of it.
void Fifo::error(uint32_t code) {
    error_ = code;
    chip_.pfifo.raise(kFifoDmaPush, kSuspended);
    store();
    stopped_ = true;
    chip_.raise(chip_.pfifo, kPusherError);
}

void Fifo::jump(uint32_t to) {
    get_ = to & kAddressMask;
    chip_.pfifo.set(kFifoGet, get_);
    if (++empty_jumps_ >= kLoops) parked_ = stopped_ = true;
}

void Fifo::decode(uint32_t word) {
    if ((word & 0xE0000003) == 0x20000000 || (word & 3) == 1) return jump(word);
    if ((word & 3) == 2) {
        if (in_call_) return error(kErrorCall);
        in_call_ = true;
        return_to_ = get_ + 4;
        return jump(word);
    }
    if (word == 0x00020000) {
        if (!in_call_) return error(kErrorReturn);
        in_call_ = false;
        return jump(return_to_);
    }
    const uint32_t kind = word & 0xE0030003;
    if (kind != 0 && kind != 0x40000000) return error(kErrorCommand);
    same_method_ = kind != 0;
    state_method_ = word & 0x1FFC;
    state_subchannel_ = word >> 13 & 7;
    count_ = word >> 18 & 0x7FF;
    get_ += 4;
    chip_.pfifo.set(kFifoGet, get_);
}

void Fifo::run() {
    empty_jumps_ = 0;
    parked_ = false;
    load();
    for (;;) {
        if (attention_.load(std::memory_order_acquire) && threaded_) {
            store();
            {
                std::unique_lock<std::mutex> lock(m_);
                serve(lock);
                if (over_) return;
            }
            load();
        }
        if (!may_run()) break;
        if (bind_waits_) {                                          // the game has brought the channel's context in: now the object can be bound
            bind_waits_ = false;
            bind(waiting_subchannel_, waiting_handle_, true);
        }
        bool empty = false;
        while (!stopped_ && !attention_.load(std::memory_order_acquire)) {
            if (get_ == (chip_.pfifo.get(kFifoPut) & kAddressMask)) { empty = true; break; }
            uint32_t word;
            if (!fetch(word)) { error(kErrorProtection); break; }
            if (!count_) { decode(word); continue; }
            // Get moves on before the method runs: what the game sees is that the word was read, and the status register that something is still being done with it.
            get_ += 4;
            chip_.pfifo.set(kFifoGet, get_);
            empty_jumps_ = 0;
            const uint32_t now = state_method_;
            --count_;
            if (!same_method_) state_method_ = (state_method_ + 4) & 0x1FFC;
            method(state_subchannel_, now, word);
        }
        // With something new to look at the thread goes round again; without a thread that is inline_run's to do. A stop is looked at by may_run.
        const bool news = attention_.load(std::memory_order_acquire);
        if (parked_ || (news ? !threaded_ : empty)) break;
    }
    store();
}

void Fifo::reset() {
    get_ = state_method_ = state_subchannel_ = count_ = return_to_ = error_ = 0;
    same_method_ = in_call_ = stopped_ = stalled_ = bind_waits_ = parked_ = false;
    held_ = 0;
}

// Methods given from outside, in the words of a pushbuffer. There is nothing to jump in and nobody to end a stop.
void Fifo::run_words(std::span<const uint32_t> words) {
    const bool stopped = stopped_, stalled = stalled_;
    const uint32_t held = held_;
    direct_ = true;
    const uint32_t size = chip_.host.ram().size();
    chip_.front_end.default_memory({0, size ? size - 1 : 0});
    if (!objects_[0].klass) objects_[0] = {0, 0, 0x97};
    for (size_t at = 0; at < words.size();) {
        const uint32_t word = words[at++], kind = word & 0xE0030003;
        if (kind != 0 && kind != 0x40000000) { chip_.unknowns.once("a word that is no method among words without a pushbuffer"); continue; }
        uint32_t now = word & 0x1FFC;
        for (uint32_t count = word >> 18 & 0x7FF; count && at < words.size(); --count) {
            method(word >> 13 & 7, now, words[at++]);
            if (kind == 0) now = (now + 4) & 0x1FFC;
        }
    }
    direct_ = false;
    stopped_ = stopped;                                             // what stops the pushbuffer, if there is one, is still so
    stalled_ = stalled;
    held_ = held;
}

}  // namespace nue::legacy::xbox::gfx
