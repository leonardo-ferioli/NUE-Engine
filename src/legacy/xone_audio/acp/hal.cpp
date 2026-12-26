#include "acp/hal.hpp"

namespace nue::legacy::xone::audio::acp {

Hal::Hal() { vtable = vtable_named<Interface<IAcpHal>, &Hal::Connect, &Hal::Disconnect, &Hal::SubmitCommand, &Hal::PopMessage, &Hal::AddRef, &Hal::Release>("IAcpHal"); }
Hal::~Hal() { Disconnect(); }
uint32_t Hal::Release() { const uint32_t left = references_.fetch_sub(1) - 1; if (!left) delete this; return left; }

HResult Hal::Connect(uint32_t commands, uint32_t messages) {
    if (!commands || !messages) return E_InvalidArg;
    std::lock_guard lock(mutex_);
    if (connected_) return hresult_from_win32(1247);        // ERROR_ALREADY_INITIALIZED
    room_ = commands;
    commands_.clear();
    messages_.open(messages);
    shape_ = std::make_unique<Shape>(messages_);
    ending_ = false;
    nue_thread_desc d{};
    d.struct_size = sizeof d;
    d.name = "audio processor";
    d.priority = NUE_THREAD_PRIORITY_HIGH;
    if (nue_thread_create(&d, [](void* self) { static_cast<Hal*>(self)->work(); return 0; }, this, &thread_) < 0) { shape_.reset(); return E_OutOfMemory; }
    connected_ = true;
    return S_Ok;
}

HResult Hal::Disconnect() {
    {
        std::lock_guard lock(mutex_);
        if (!connected_) return S_False;
        connected_ = false;
        ending_ = true;
    }
    change_.notify_all();
    nue_thread_join(thread_, nullptr);                      // it finishes the command it is in; the rest is lost
    shape_.reset();
    messages_.post(Message::make(Message::kDisconnected, 0));
    return S_Ok;
}

// Commands take effect in their order, as soon as possible: `when` counts the processor's own frames, and titles seen so far pass -1, no matter when.
HResult Hal::SubmitCommand(uint32_t command, uint64_t id, uint32_t, const void* data, uint32_t) {
    static constexpr struct { uint32_t kind, words; } kKnown[] = {{kStartGraph, 2}, {kRegisterMessages, 1}, {kStartXma, 1}, {kAdvanceDma, 2}, {kXmaInputFilled, 2}};
    Command c{command, id, {}};
    bool known = false;
    for (const auto& k : kKnown) if (k.kind == command) { if (!data) return E_Pointer; std::memcpy(c.data, data, k.words * 4); known = true; }
    if (!known) { static std::atomic<bool> told; if (!told.exchange(true)) NUE_LOGW("xone", "audio processor: command %u is not known", command); }
    {
        std::lock_guard lock(mutex_);
        if (!connected_) return hresult_from_win32(2250);   // ERROR_NOT_CONNECTED
        if (commands_.size() >= room_) return hresult_from_win32(1816);        // ERROR_NOT_ENOUGH_QUOTA
        commands_.push_back(c);
    }
    change_.notify_one();
    return S_Ok;
}

uint8_t Hal::PopMessage(Message* out) { return out && messages_.take(*out); }

void Hal::work() {
    std::unique_lock lock(mutex_);
    for (;;) {
        change_.wait(lock, [&] { return ending_ || !commands_.empty(); });
        if (ending_) return;
        const Command c = commands_.front();
        commands_.pop_front();
        lock.unlock();
        run(c);
        if (c.id) messages_.post(Message::command(c.kind, c.id));                // without a number nobody waits for it
        lock.lock();
    }
}

void Hal::run(const Command& c) {
    switch (c.kind) {
        case kStartGraph: shape_->run(c.data[1], c.data[0]); break;
        case kRegisterMessages: messages_.want(c.data[0]); break;
        case kStartXma: shape_->start_xma(c.data[0]); break;
        case kAdvanceDma: shape_->advance_dma(c.data[0], c.data[1]); break;
        case kXmaInputFilled: shape_->fill_xma(c.data[0], c.data[1]); break;
    }
}

}  // namespace nue::legacy::xone::audio::acp
