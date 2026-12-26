#include "socket/reactor.hpp"

#include "nue/core.h"

#include <thread>
#include <unordered_map>

namespace nue::legacy::xone::net {
namespace {

class Reactor {
public:
    Reactor() {
        // A datagram to itself wakes it up: the same on every system.
        const Address a = Address::loopback(kInet);
        Address mine;
        if (host::open(kInet, kDatagram, 0, bell_) || host::bind(bell_, a) || host::local_name(bell_, mine) || host::connect(bell_, mine)) fatal("xone: this machine has no loopback network");
        std::thread([this] { run(); }).detach();
    }
    void watch(Socket& s, host::Fd fd, uint32_t wanted) {
        std::lock_guard lock(mutex_);
        const auto it = watched_.find(&s);
        if (!wanted) { if (it == watched_.end()) return; watched_.erase(it); }
        else if (it == watched_.end()) watched_.emplace(&s, Entry{Ref<Socket>(&s), fd, wanted});
        else if (it->second.wanted == wanted) return;
        else it->second.wanted = wanted;
        if (sleeping_) { sleeping_ = false; ring(); }
    }

private:
    struct Entry { Ref<Socket> socket; host::Fd fd; uint32_t wanted; };
    void ring() {
        char byte = 0;
        const host::Buffer b{1, &byte};
        uint32_t sent;
        host::send(bell_, &b, 1, 0, nullptr, sent);
    }
    void run() {
        nue_thread_set_current_name("guest network");
        std::vector<host::Poll> polls;
        std::vector<Ref<Socket>> sockets;
        for (;;) {
            polls.assign(1, {bell_, host::kRead, 0});
            sockets.clear();                                // outside the lock: it may be the last reference
            {
                std::lock_guard lock(mutex_);
                for (auto& [key, e] : watched_) { polls.push_back({e.fd, e.wanted, 0}); sockets.push_back(e.socket); }
                sleeping_ = true;
            }
            host::poll(polls.data(), polls.size(), -1);
            { std::lock_guard lock(mutex_); sleeping_ = false; }
            if (polls[0].ready) {
                char bytes[16];
                const host::Buffer b{sizeof bytes, bytes};
                uint32_t flags = 0, n;
                while (host::receive(bell_, &b, 1, flags = 0, nullptr, n) == kOk) {}
            }
            for (size_t i = 0; i < sockets.size(); ++i) if (polls[i + 1].ready) sockets[i]->on_ready(polls[i + 1].ready);
        }
    }
    host::Fd bell_ = host::kNone;
    std::mutex mutex_;
    std::unordered_map<Socket*, Entry> watched_;
    bool sleeping_ = false;
};

}  // namespace

static std::atomic<Reactor*> g_reactor;
void watch(Socket& socket, host::Fd fd, uint32_t wanted) {
    if (!wanted && !g_reactor.load(std::memory_order_acquire)) return;
    static Reactor* r = [] { auto* p = new Reactor; g_reactor.store(p, std::memory_order_release); return p; }();       // lives as long as the process
    r->watch(socket, fd, wanted);
}

}  // namespace nue::legacy::xone::net
