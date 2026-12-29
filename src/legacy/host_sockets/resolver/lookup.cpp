// Lookup: a question in a thread that nobody waits for when its answer is not wanted any more.
#include "resolver/ask.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

namespace nue::legacy::host_sockets {
namespace {
using Then = std::function<void(const Resolved&)>;

class Answered final : public Lookup {                      // from the start
public:
    explicit Answered(Resolved r) : result_(std::move(r)) {}
    bool done() const override { return true; }
    const Resolved& result() const override { return result_; }
    bool wait(uint32_t) override { return true; }
private:
    const Resolved result_;
};
std::unique_ptr<Lookup> answered(Resolved r, const Then& then) {
    auto lookup = std::make_unique<Answered>(std::move(r));
    if (then) then(lookup->result());
    return lookup;
}

struct Shared {                                             // belongs to the Lookup and to the thread, whichever goes last
    std::mutex mutex;
    std::condition_variable changed;
    bool done = false, forgotten = false, telling = false;
    std::thread::id teller;
    Resolved result;                                        // written once, before `done`
};
class Asked final : public Lookup {
public:
    explicit Asked(std::shared_ptr<Shared> s) : s_(std::move(s)) {}
    ~Asked() override {
        std::unique_lock lock(s_->mutex);
        s_->forgotten = true;
        if (s_->teller != std::this_thread::get_id()) s_->changed.wait(lock, [&] { return !s_->telling; });      // unless `then` itself lets go of us
    }
    bool done() const override { std::lock_guard lock(s_->mutex); return s_->done; }
    const Resolved& result() const override { return s_->result; }
    bool wait(uint32_t milliseconds) override {
        std::unique_lock lock(s_->mutex);
        return s_->changed.wait_for(lock, std::chrono::milliseconds(milliseconds), [&] { return s_->done; });
    }
private:
    const std::shared_ptr<Shared> s_;
};

void answer(const std::shared_ptr<Shared>& s, Resolved r, const Then& then) {
    {
        std::lock_guard lock(s->mutex);
        if (s->forgotten) return;
        s->result = std::move(r);
        s->done = true;
        s->telling = bool(then);
        s->teller = std::this_thread::get_id();
    }
    s->changed.notify_all();
    if (!then) return;
    then(s->result);
    {
        std::lock_guard lock(s->mutex);
        s->telling = false;
    }
    s->changed.notify_all();
}

bool is_localhost(std::string_view name) {
    if (name.ends_with('.')) name.remove_suffix(1);
    constexpr std::string_view kName = "localhost";
    return std::equal(name.begin(), name.end(), kName.begin(), kName.end(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; });
}
}  // namespace

std::unique_ptr<Lookup> host::look_up_with(Ask ask, std::string name, Then then) {
    auto s = std::make_shared<Shared>();
    auto lookup = std::make_unique<Asked>(s);
    try {
        std::thread([s, ask = std::move(ask), name = std::move(name), then] { answer(s, ask(name), then); }).detach();
    } catch (const std::system_error&) {                    // no thread to be had
        answer(s, {Error::NameTryAgain, {}, {}}, then);
    }
    return lookup;
}

std::unique_ptr<Lookup> look_up(std::string_view name, Reach reach, Then then) {
    Address a;
    if (parse(name, a)) return answered({Error::None, std::string(name), {a}}, then);
    if (is_localhost(name)) {
        Address six;
        six.v6 = true;
        six.bytes[15] = 1;
        return answered({Error::None, "localhost", {Address::ipv4(0x7F000001), six}}, then);
    }
    if (reach != Reach::Internet || name.empty()) return answered({Error::NameNotFound, {}, {}}, then);
    return host::look_up_with(host::ask_system, std::string(name), std::move(then));
}

}  // namespace nue::legacy::host_sockets
