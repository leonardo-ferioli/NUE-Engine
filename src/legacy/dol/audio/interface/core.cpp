#include "interface/core.hpp"

#include "common/programs.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dol::audio {
namespace { constexpr uint32_t kStubAt = 0x01000000; }

Core::Core(Machine& machine, std::span<uint8_t> audio_ram, std::function<void()> interrupt)
    : machine_(machine), audio_ram_(audio_ram), outbox_(std::move(interrupt)) {}

void Core::reset(bool from_rom) {
    program_ = {};
    resting_.clear();
    outbox_.clear();
    full_ = signal_ = asked_ = begun_ = false;
    change_words_ = 0;
    loader_ = {};
    rom_ = from_rom || stub_.empty();
    if (!rom_) {
        program_.id = ++last_id_;
        program_.address = kStubAt;
        make(stub_);
    }
}

void Core::load_stub() {
    const std::span<uint8_t> code = machine_.memory.span(kStubAt, 1024);
    stub_.assign(code.begin(), code.end());
    if (stub_.empty()) DOL_AUDIO_LOG(NUE_LOG_WARN, "the DSP is to start with what lies at 01000000, and there is no memory");
    reset(false);
}

void Core::halt(bool on) {
    halted_ = on;
    outbox_.set_running(!on);
    if (on) return;
    if (!begun_) begin();
    if (signal_) signal();
    if (full_) take();
}

void Core::signal() {
    signal_ = halted_;
    if (!halted_ && program_.model) program_.model->signal();
}

void Core::begin() {
    begun_ = true;
    if (rom_) outbox_.send(Loader::kReady);
    else program_.model->start();
}

void Core::write_low(uint16_t value) {
    inbox_ = (inbox_ & 0xFFFF0000) | value;
    full_ = true;
    if (!halted_) take();
}

void Core::take() {
    full_ = false;
    receive(inbox_);
}

void Core::receive(uint32_t mail) {
    if (change_words_) {
        change_[change_.size() - change_words_] = mail;
        if (!--change_words_) change_programs();
        return;
    }
    if (rom_) {
        switch (loader_.mail(mail)) {
            case Loader::Answer::None: break;
            case Loader::Answer::Unknown: outbox_.send(0xFEEE0000 | (mail & 0xFFFF)); break;
            case Loader::Answer::Start: boot(loader_.address, loader_.length, loader_.start); break;
        }
        return;
    }
    if (asked_ && mail >> 16 == 0xCDD1) {
        asked_ = false;
        if (mail == 0xCDD10001) { change_words_ = uint32_t(change_.size()); return; }
        if (mail == 0xCDD10002) { enter_rom(); return; }
    }
    program_.model->mail(mail);
}

void Core::enter_rom() {
    program_ = {};
    resting_.clear();                                               // the SDK does this after its last program only
    outbox_.clear();
    loader_ = {};
    rom_ = true;
    outbox_.send(Loader::kReady);
}

// Three words say where the data of the running program are to be kept (nothing for one that is done), three which program comes, and four how it begins: at its start, or
// where it stopped, with its data. A model has its data in itself, so the memory that the game set aside for them stays as it is.
void Core::change_programs() {
    if (change_[1] & 0xFFFF) resting_.push_back(std::move(program_));
    program_ = {};
    const uint32_t address = change_[3], length = change_[4] & 0xFFFF, start = change_[6] & 0xFFFF;
    const bool goes_on = (change_[8] & 0xFFFF) != 0;
    const auto kept = std::find_if(resting_.begin(), resting_.end(), [&](const Program& p) { return p.address == address && p.length == length; });
    if (kept != resting_.end()) {
        Program found = std::move(*kept);
        resting_.erase(kept);
        if (goes_on) {
            program_ = std::move(found);
            outbox_.send(kTaskResumed);
            outbox_.interrupt();
            program_.model->resume();
            return;
        }
    } else if (goes_on) {
        DOL_AUDIO_LOG(NUE_LOG_WARN, "the DSP is to go on with a program that never ran here (%u bytes at %08X): it starts anew", unsigned(length), unsigned(address));
    }
    boot(address, length, start);
}

void Core::boot(uint32_t address, uint32_t length, uint32_t start) {
    rom_ = false;
    asked_ = false;
    program_.id = ++last_id_;
    program_.address = address;
    program_.length = length;
    program_.start = start;
    const std::span<uint8_t> code = machine_.memory.span(address, length);
    if (code.empty()) DOL_AUDIO_LOG(NUE_LOG_WARN, "a DSP program is not in memory: %u bytes at %08X", unsigned(length), unsigned(address));
    make(code);
    program_.model->start();
}

void Core::make(std::span<const uint8_t> code) {
    const uint32_t id = program_.id;                                // a program that waits, or is gone, has no mailbox
    const auto port = [this, id] {
        return DspPort{machine_, audio_ram_,
                       [this, id](uint32_t mail) {
                           if (id != program_.id) return;
                           if (mail == kTaskYields || mail == kTaskDone) asked_ = true;
                           outbox_.send(mail);
                       },
                       [this, id] { if (id == program_.id) outbox_.interrupt(); }};
    };
    for (const MakeProgram maker : makers_)
        if ((program_.model = maker(code, port()))) return;
    DOL_AUDIO_LOG(NUE_LOG_WARN, "no model of a DSP program: %u bytes at %08X, start %04X, hash %08X. It is silent", unsigned(code.size()), unsigned(program_.address),
                  unsigned(program_.start), unsigned(program_hash(code)));
    program_.model = make_silent(port());
}

}  // namespace nue::legacy::dol::audio
