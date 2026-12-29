// Lookup: what is answered at once, and what a thread asks the system.
#include "resolver/ask.hpp"
#include "system/later.hpp"

#include <algorithm>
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

class Asked final : public Lookup {
public:
    explicit Asked(std::shared_ptr<host::Later<Resolved>> later) : later_(std::move(later)) {}
    ~Asked() override { later_->forget(); }
    bool done() const override { return later_->done(); }
    const Resolved& result() const override { return later_->result(); }
    bool wait(uint32_t milliseconds) override { return later_->wait(milliseconds); }
private:
    const std::shared_ptr<host::Later<Resolved>> later_;
};

bool is_localhost(std::string_view name) {
    if (name.ends_with('.')) name.remove_suffix(1);
    constexpr std::string_view kName = "localhost";
    return std::equal(name.begin(), name.end(), kName.begin(), kName.end(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; });
}
}  // namespace

std::unique_ptr<Lookup> host::look_up_with(Ask ask, std::string name, Then then) {
    auto work = [ask = std::move(ask), name = std::move(name)] { return ask(name); };
    return std::make_unique<Asked>(Later<Resolved>::start(std::move(work), std::move(then), {Error::NameTryAgain, {}, {}}));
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
