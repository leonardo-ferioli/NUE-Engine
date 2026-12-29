// PFIFO's working part: the pusher, which reads the pushbuffer from get to put, and the puller, which gives each method to the object bound to its subchannel. In
// between the game's code may stop it, look at how far it got, and go on.
#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

namespace nue::legacy::xbox::gfx {

struct Chip;

class Fifo {
public:
    explicit Fifo(Chip& chip);
    ~Fifo();
    void stop();                                                    // the thread is over; nothing runs after this

    // ---- the processor's thread
    void kick();                                                    // something that the pusher looks at has changed: put, an interrupt that was acknowledged, a flip
    // Runs `f` where the FIFO runs, between two methods, and returns when it is done. A store that stops the FIFO goes this way: after it nothing more is executed.
    void call(const std::function<void()>& f);
    void post(std::function<void()> f);                             // the same without waiting
    void finish();                                                  // until nothing runs: at put, or at a stop
    void look() { if (!threaded_ && parked_) kick(); }              // the game looks how far it got: without a thread, this is when a pusher that waits for a patch tries again
    bool busy() const { return busy_.load(std::memory_order_acquire); }

    // ---- where the FIFO runs
    void run_words(std::span<const uint32_t> words);                // methods without a pushbuffer
    void hold(uint32_t interrupt);                                  // no method until the game has acknowledged this bit of PGRAPH's status
    void stall();                                                   // no method while the two flip counters are equal
    void reset();                                                   // PFIFO was switched off
    void forget_objects() { objects_ = {}; }                        // PGRAPH was
    bool direct() const { return direct_; }                         // the words of run_words
    uint32_t subchannel() const { return subchannel_; }             // of the method that runs

    // The table of handles in instance memory (ramht.cpp). False: no such handle for this channel.
    bool find_handle(uint32_t handle, uint32_t& context) const;

private:
    struct Object { uint32_t handle, instance, klass; };

    // thread.cpp
    void thread();
    void serve(std::unique_lock<std::mutex>& lock);
    void inline_run();
    // pusher.cpp
    void run();
    bool may_run();
    void load();
    void store();
    bool fetch(uint32_t& word);
    void decode(uint32_t word);
    void jump(uint32_t to);
    void error(uint32_t code);
    // puller.cpp
    void method(uint32_t subchannel, uint32_t method, uint32_t value);
    void bind(uint32_t subchannel, uint32_t handle, bool asked);
    void show_object(uint32_t subchannel);

    Chip& chip_;
    const bool threaded_;
    std::thread thread_;

    std::mutex m_;
    std::condition_variable wake_, done_;
    std::vector<std::function<void()>> requests_;
    uint64_t kicks_ = 0, seen_ = 0;
    bool idle_ = true, over_ = false;
    std::atomic<bool> attention_{false}, busy_{false};
    bool running_ = false;                                          // without a thread: inside run()

    // The pusher between two words; in PFIFO's registers whenever it does not run.
    uint32_t get_ = 0, state_method_ = 0, state_subchannel_ = 0, count_ = 0, return_to_ = 0, error_ = 0;
    bool same_method_ = false, in_call_ = false;
    uint32_t base_ = 0, limit_ = 0;                                 // the memory object that the pushbuffer lies in
    uint32_t page_number_ = ~0u;
    const uint8_t* page_ = nullptr;
    uint32_t empty_jumps_ = 0;                                      // jumps with no method between them
    bool parked_ = false;                                           // it only jumps around: the game waits to patch the jump

    bool stopped_ = false;                                          // a method asked for one of the two below, or there was an error
    uint32_t held_ = 0;
    bool stalled_ = false;
    bool bind_waits_ = false;                                       // the object that asked for a context switch
    uint32_t waiting_subchannel_ = 0, waiting_handle_ = 0;

    std::array<Object, 8> objects_{};
    uint32_t subchannel_ = 0;
    bool direct_ = false;
};

}  // namespace nue::legacy::xbox::gfx
